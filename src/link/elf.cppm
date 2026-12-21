// Linux x86-64 executables, from the ELF gABI and the System V AMD64 psABI, and AArch64 Linux
// executables, from ELF for the Arm 64-bit Architecture (aaelf64) and the Arm ARM's instruction
// encodings.
export module ycxx.link.elf;

export import ycxx.obj;
export import ycxx.link.elf.shared;
import std;
import ycxx.diagnostics;
import ycxx.link;
export import ycxx.obj.archive;
import ycxx.obj.elf;

export namespace ycxx::link::elf {

struct dynamic_options {
  std::string interpreter;
  std::vector<shared_object> libraries;
};

using archive_input = obj::archive::input;

using static_operand = std::variant<std::reference_wrapper<const obj::object>, std::reference_wrapper<const archive_input>>;

// Include ordinary objects at their operand positions and select archive members in response
// to outstanding nonweak references. The returned objects are ready for startup and layout.
std::expected<std::vector<obj::object>, std::string> select_archive_members(std::span<const static_operand> operands);

// Remove duplicate COMDAT groups before examining startup symbols and assigning addresses.
std::expected<void, std::string> select_comdat_groups(std::span<obj::object> objects, bool dynamic);

// Link in-memory x86-64 or AArch64 Linux objects, all of one machine. AArch64 links apply
// aaelf64's CALL26, JUMP26, ADR_PREL_PG_HI21, ADD and LDSTn_ABS_LO12_NC, ADR_GOT_PAGE,
// LD64_GOT_LO12_NC, ABS64, ABS32, PREL32 and PREL64 relocations; a GOT access of a definition
// becomes ADRP and ADD (#2022), and other GOT slots are filled at link time. The caller supplies
// the entry definition in code and handles process startup and exit, after selecting any COMDAT
// groups. Standard x86-64 sections support ABS64, 32S, PC32 and PLT32
// relocations. Static links support GOTPCREL and canonical REX_GOTPCRELX address loads.
// The ET_EXEC image has load segments and a non-executable stack.
// It has no section table. `entry` names a nonlocal symbol. Dynamic links support direct calls
// to functions provided by the supplied libraries. `startup`, when supplied, is generated
// for this output and is not a relocatable input to the GNU property merge.
std::expected<std::vector<std::uint8_t>, std::string> link(std::span<const obj::object> objects,
                                                        std::string_view entry = "_start",
                                                        const dynamic_options* dynamic = nullptr,
                                                        std::optional<obj::object> startup = std::nullopt);

// Like `link`, retaining the referring object and symbol when the linker cannot find a definition.
std::expected<std::vector<std::uint8_t>, ycxx::link::error> link_with_details(
    std::span<const obj::object> objects, std::string_view entry, const dynamic_options* dynamic,
    std::optional<obj::object> startup);

// Emit a leaf x86-64 ET_DYN shared object without imports or loader-time relocations. AArch64
// shared objects come from the hosted linker (`hosted::options::soname`).
std::expected<std::vector<std::uint8_t>, std::string> link_shared(std::span<const obj::object> objects,
                                                               std::string_view soname);

}  // namespace ycxx::link::elf

namespace ycxx::link::elf {
namespace {

using bytes = std::vector<std::uint8_t>;
using obj::binding;
using obj::reloc_kind;

constexpr std::uint16_t et_exec = 2, et_dyn = 3, em_x86_64 = 62, em_aarch64 = 183;
constexpr std::uint16_t header_size = 64, program_header_size = 56;
constexpr std::uint32_t pt_load = 1, pt_dynamic = 2, pt_interp = 3, pt_phdr = 6, pt_gnu_stack = 0x6474e551;
constexpr std::uint64_t dt_null = 0, dt_needed = 1, dt_hash = 4, dt_strtab = 5, dt_symtab = 6;
constexpr std::uint64_t dt_rela = 7, dt_relasz = 8, dt_relaent = 9, dt_strsz = 10, dt_syment = 11;
constexpr std::uint64_t symbol_size = 24, rela_size = 24, dynamic_entry_size = 16, slot_size = 8, thunk_size = 6;
constexpr std::uint32_t r_x86_64_glob_dat = 6, r_aarch64_glob_dat = 1025;
constexpr std::uint64_t aarch64_thunk_size = 16;
constexpr std::uint32_t pf_x = 1, pf_w = 2, pf_r = 4;
constexpr std::uint64_t image_base = 0x400000, page_size = 0x1000;
// Keep the image below the 4-level x86-64 user address limit and keep file offsets representable.
constexpr std::uint64_t image_size_limit = (std::uint64_t{1} << 47) - image_base;
constexpr auto max_align_log2 = std::countr_zero(image_base);
// AArch64 Linux kernels use 4, 16 or 64 KiB pages. Each load segment's addresses start on a page
// of the largest size of its own, congruent with its file offset modulo that size, so the
// image loads with any of them while file offsets stay 4 KiB-aligned.
constexpr std::uint64_t aarch64_max_page = 0x10000;

enum class group { text, read_only, data, init_array, bss, count };

struct section_kind {
  std::string_view segment, name;
  std::uint32_t flags;
  group output;
};

using namespace obj::section_flags;
constexpr auto instruction_flags = pure_instructions | some_instructions;
constexpr std::array section_kinds{
    section_kind{"__TEXT", "__text", regular, group::text},
    section_kind{"__TEXT", "__cstring", cstring_literals, group::read_only},
    section_kind{"__TEXT", "__const", regular, group::read_only},
    section_kind{"__TEXT", "__eh_frame", regular, group::read_only},  // retain CFI bytes without runtime discovery
    section_kind{"__DATA", "__const", regular, group::read_only},  // pointers are fixed at link time
    section_kind{"__DATA", "__data", regular, group::data},
    section_kind{"__DATA", "__init_array", regular, group::init_array},
    section_kind{"__DATA", "__bss", zerofill, group::bss},
};
// Linux LSDAs, beside the frames that point at them (#1991, #1931).
constexpr section_kind exception_tables{"__TEXT", "__gcc_except", regular, group::read_only};

struct section_ref { std::size_t object, section; };
struct definition { std::size_t object; const obj::symbol* symbol; };
using definitions = std::map<std::string_view, definition, std::less<>>;

using got_key = std::variant<std::string_view, std::pair<std::size_t, std::uint32_t>>;

struct got_slot {
  std::size_t index;
  std::optional<definition> target;
};

got_key slot_key(std::size_t object, std::uint32_t index, const obj::symbol& symbol) {
  if (symbol.bind == binding::local) return std::pair{object, index};
  return symbol.name_view();
}

bool is_got_address(reloc_kind kind) {
  return kind == reloc_kind::got_rel32 || kind == reloc_kind::x86_64_rex_gotpcrelx ||
         kind == reloc_kind::got_page21 || kind == reloc_kind::got_pageoff12;
}

struct load_segment {
  std::uint32_t flags;
  std::uint64_t offset, file_size, memory_size;
  std::uint64_t bias = 0;  // added to image_base + offset for the segment's addresses (AArch64)
};

enum class patch_kind { ordinary, import_call, got_load, relax_got };

struct patch {
  std::uint64_t offset, value;
  std::size_t width;
  section_ref source;
  patch_kind kind;
  std::string_view symbol;

  bool is_got_load() const { return kind == patch_kind::got_load || kind == patch_kind::relax_got; }

  std::size_t prefix_size() const {
    switch (kind) {
      case patch_kind::ordinary: return 0;
      case patch_kind::import_call: return 1;
      case patch_kind::got_load:
      case patch_kind::relax_got: return 3;
    }
    std::unreachable();
  }
};

using import_indices = std::map<std::string_view, std::uint32_t, std::less<>>;

struct dynamic_layout {
  std::uint64_t interpreter, strings, symbols, hash, rela, read_only_end;
  std::uint64_t thunks = 0, table = 0, slots = 0;
  bool aarch64 = false;
  std::uint64_t text_bias = 0, data_bias = 0;  // the AArch64 code and data segments' address biases
  bytes names{0};
  std::vector<std::uint32_t> needed;
  std::vector<std::uint32_t> symbol_names;

  std::uint64_t table_size() const { return (needed.size() + 9) * dynamic_entry_size; }
  std::uint64_t rela_size_bytes() const { return symbol_names.size() * rela_size; }
  std::uint64_t thunk_bytes() const { return aarch64 ? aarch64_thunk_size : thunk_size; }
  std::uint64_t thunk_address(std::size_t index) const { return image_base + thunks + text_bias + index * thunk_bytes(); }
  std::uint64_t slot_address(std::size_t index) const { return image_base + slots + data_bias + index * slot_size; }
};

constexpr std::uint64_t align_up(std::uint64_t offset, std::uint64_t align) {
  return (offset + align - 1) & ~(align - 1);
}

std::optional<std::uint32_t> displacement(std::uint64_t target, std::uint64_t pc, std::int64_t addend) {
  // Image addresses fit in 47 bits. Bound the addend before adding it.
  const auto delta = static_cast<std::int64_t>(target) - static_cast<std::int64_t>(pc);
  if (addend < std::numeric_limits<std::int32_t>::min() - delta ||
      addend > std::numeric_limits<std::int32_t>::max() - delta) return std::nullopt;
  return static_cast<std::uint32_t>(delta + addend);
}

bool executable(const obj::section& s) { return s.segment == "__TEXT" && s.name == "__text"; }

// AMD64 psABI B.2: the relaxed LEA uses the MOV's destination register and RIP-relative operand.
bool canonical_got_load(const obj::section& s, const obj::reloc& r) {
  if (!executable(s) || r.offset < 3 || r.addend != -4) return false;
  const auto rex = s.bytes[r.offset - 3];
  return (rex == 0x48 || rex == 0x4c) && s.bytes[r.offset - 2] == 0x8b && (s.bytes[r.offset - 1] & 0xc7) == 0x05;
}

std::unexpected<std::string> object_error(const obj::object& o, std::string_view reason) {
  return std::unexpected(std::format("{}: {}", o.name.empty() ? "ELF input" : o.name, reason));
}

std::unexpected<std::string> section_error(const obj::object& o, const obj::section& s, std::string_view reason) {
  return object_error(o, std::format("{},{}: {}", s.segment, s.name, reason));
}

std::expected<void, std::string> register_symbols(const auto& objects, std::size_t oi, definitions& globals) {
  const auto& o = objects[oi];
  for (const obj::symbol& s : o.symbols) {
    const auto name = s.name_view();
    if (s.bind != binding::local && s.bind != binding::global && s.bind != binding::hidden) {
      return object_error(o, std::format("unsupported binding for symbol '{}'", name));
    }
    if ((name.empty() && s.bind != binding::local) || name.contains('\0')) {
      return object_error(o, "invalid ELF symbol name");
    }
    if (s.bind == binding::local && (!s.defined() || s.weak)) {
      return object_error(o, std::format("invalid local symbol '{}'", name));
    }
    if (!s.defined()) {
      if (s.offset != 0) return object_error(o, std::format("undefined symbol '{}' has a section offset", name));
      continue;
    }
    if (*s.section >= o.sections.size() || s.offset > o.sections[*s.section].size()) {
      return object_error(o, std::format("symbol '{}' is outside its section", name));
    }
    if (s.bind == binding::local) continue;
    auto [existing, inserted] = globals.try_emplace(name, definition{oi, &s});
    if (inserted || s.weak) continue;
    if (!existing->second.symbol->weak) {
      const auto symbol = diagnostics::linker_symbol_text(name, diagnostics::CxxSymbolFormat::elf);
      const auto first_index = existing->second.object;
      if (first_index == oi)
        return object_error(o, std::format("duplicate symbol {} is defined twice in this input", symbol));

      const auto& first = objects[first_index];
      auto first_label = first.name.empty() ? std::format("ELF input #{}", first_index + 1)
                                           : diagnostics::display_diagnostic_text(first.name);
      auto second_label = o.name.empty() ? std::format("ELF input #{}", oi + 1) : o.name;
      // A trace can display a raw invalid byte the same way as a written hex escape.
      if (first_label == diagnostics::display_diagnostic_text(second_label)) {
        if (!first.name.empty()) first_label += std::format(" (input #{})", first_index + 1);
        if (!o.name.empty()) second_label += std::format(" (input #{})", oi + 1);
      }
      return std::unexpected(std::format("duplicate symbol {} in {} and {}", symbol, first_label, second_label));
    }
    existing->second = {oi, &s};
  }
  return {};
}

void write_word(std::span<std::uint8_t> out, std::uint64_t value) {
  for (std::size_t i = 0; i < out.size(); ++i) out[i] = static_cast<std::uint8_t>(value >> (8 * i));
}

template <std::unsigned_integral T>
void append(bytes& out, T value) {
  const auto offset = out.size();
  out.resize(offset + sizeof(T));
  write_word(std::span(out).subspan(offset), value);
}

void write_program_header(bytes& out, std::uint32_t type, std::uint32_t flags, std::uint64_t offset,
                          std::uint64_t address, std::uint64_t file_size, std::uint64_t memory_size,
                          std::uint64_t alignment) {
  append(out, type);
  append(out, flags);
  append(out, offset);
  append(out, address);  // p_vaddr
  append(out, address);  // p_paddr is unused by Linux
  append(out, file_size);
  append(out, memory_size);
  append(out, alignment);
}

bytes write_headers(std::uint16_t machine, std::uint64_t entry, std::uint16_t program_count,
                    std::span<const load_segment> loads, const dynamic_layout* dynamic, std::uint64_t interpreter_size) {
  bytes out{0x7f, 'E', 'L', 'F', 2, 1, 1};  // ELFCLASS64, ELFDATA2LSB, EV_CURRENT
  out.resize(16, 0);                        // ELFOSABI_NONE and padding
  append(out, et_exec);
  append(out, machine);
  append(out, std::uint32_t{1});           // e_version
  append(out, entry);
  append(out, std::uint64_t{header_size}); // e_phoff
  append(out, std::uint64_t{0});           // e_shoff
  append(out, std::uint32_t{0});           // e_flags
  append(out, header_size);
  append(out, program_header_size);
  append(out, program_count);
  append(out, std::uint16_t{0});           // e_shentsize
  append(out, std::uint16_t{0});           // e_shnum
  append(out, std::uint16_t{0});           // e_shstrndx
  if (dynamic) {
    const auto size = std::uint64_t{program_count} * program_header_size;
    write_program_header(out, pt_phdr, pf_r, header_size, image_base + header_size, size, size, 8);
    write_program_header(out, pt_interp, pf_r, dynamic->interpreter, image_base + dynamic->interpreter,
                         interpreter_size, interpreter_size, 1);
  }
  for (const auto& segment : loads) {
    write_program_header(out, pt_load, segment.flags, segment.offset, image_base + segment.offset + segment.bias,
                         segment.file_size, segment.memory_size,
                         machine == em_aarch64 ? aarch64_max_page : page_size);
  }
  if (dynamic) {
    const auto size = dynamic->table_size();
    write_program_header(out, pt_dynamic, pf_r | pf_w, dynamic->table, image_base + dynamic->table + dynamic->data_bias,
                         size, size, 8);
  }
  write_program_header(out, pt_gnu_stack, pf_r | pf_w, 0, 0, 0, 0, 16);
  return out;
}

const shared_symbol* provided_symbol(const dynamic_options& options, std::string_view name) {
  for (const auto& library : options.libraries) {
    const auto found = std::ranges::lower_bound(library.exports, name, std::less<>{}, &shared_symbol::name);
    if (found != library.exports.end() && found->name == name) return &*found;
  }
  return nullptr;
}

std::expected<dynamic_layout, std::string> layout_dynamic(const dynamic_options& options, import_indices& imports,
                                                         std::uint64_t headers_end) {
  constexpr auto max_word = std::numeric_limits<std::uint32_t>::max();
  if (imports.size() >= max_word || options.libraries.size() >= max_word ||
      options.interpreter.size() >= image_size_limit - headers_end)
    return std::unexpected("ELF dynamic metadata exceeds the image size limit");
  dynamic_layout layout{};
  const auto add_name = [&](std::string_view name) -> std::optional<std::uint32_t> {
    if (name.size() >= max_word - layout.names.size()) return std::nullopt;
    const auto offset = static_cast<std::uint32_t>(layout.names.size());
    layout.names.insert(layout.names.end(), name.begin(), name.end());
    layout.names.push_back(0);
    return offset;
  };
  for (const auto& library : options.libraries) {
    const auto offset = add_name(library.soname);
    if (!offset) return std::unexpected("ELF dynamic string table exceeds the size limit");
    layout.needed.push_back(*offset);
  }
  for (auto& [name, index] : imports) {
    const auto offset = add_name(name);
    if (!offset) return std::unexpected("ELF dynamic string table exceeds the size limit");
    index = static_cast<std::uint32_t>(layout.symbol_names.size());
    layout.symbol_names.push_back(*offset);
  }
  layout.interpreter = headers_end;
  layout.strings = layout.interpreter + options.interpreter.size() + 1;
  layout.symbols = align_up(layout.strings + layout.names.size(), 8);
  const auto symbol_count = layout.symbol_names.size() + 1;  // including STN_UNDEF
  layout.hash = layout.symbols + symbol_count * symbol_size;
  layout.rela = align_up(layout.hash + 4 * (3 + symbol_count), 8);  // header, one bucket, symbol chains
  layout.read_only_end = layout.rela + std::max<std::uint64_t>(layout.rela_size_bytes(), 8);
  if (layout.read_only_end > image_size_limit)
    return std::unexpected("ELF dynamic metadata exceeds the image size limit");
  return layout;
}

std::expected<void, std::string> write_dynamic(bytes& image, const dynamic_layout& layout,
                                               const dynamic_options& options) {
  std::ranges::copy(options.interpreter, image.data() + layout.interpreter);
  std::ranges::copy(layout.names, image.data() + layout.strings);
  const auto word = [&](std::uint64_t offset, std::size_t width, std::uint64_t value) {
    write_word(std::span(image).subspan(offset, width), value);
  };
  const auto symbol_count = layout.symbol_names.size() + 1;
  word(layout.hash, 4, 1);  // a single bucket is sufficient for this undefined-only symbol table
  word(layout.hash + 4, 4, symbol_count);
  if (symbol_count > 1) word(layout.hash + 8, 4, 1);  // first symbol in the bucket
  for (std::size_t i = 0; i < layout.symbol_names.size(); ++i) {
    const auto index = i + 1;
    const auto symbol = layout.symbols + index * symbol_size;
    word(symbol, 4, layout.symbol_names[i]);
    image[symbol + 4] = 0x12;  // STB_GLOBAL / STT_FUNC, with STV_DEFAULT and SHN_UNDEF
    if (index + 1 < symbol_count) word(layout.hash + 12 + index * 4, 4, index + 1);

    const auto slot = layout.slot_address(i);
    const auto thunk = layout.thunk_address(i);
    const auto thunk_at = layout.thunks + i * layout.thunk_bytes();
    if (layout.aarch64) {
      // adrp x16, slot; ldr x17, [x16, :lo12:slot]; add x16, x16, :lo12:slot; br x17, over the
      // intra-procedure-call scratch registers (AAPCS64 §6.1.1), as a PLT entry.
      const auto pages = static_cast<std::uint32_t>(((slot >> 12) - (thunk >> 12)) & 0x1fffff);
      const auto low = static_cast<std::uint32_t>(slot & 0xfff);
      word(thunk_at, 4, 0x90000010u | (pages & 3) << 29 | (pages >> 2) << 5);
      word(thunk_at + 4, 4, 0xf9400211u | (low >> 3) << 10);
      word(thunk_at + 8, 4, 0x91000210u | low << 10);
      word(thunk_at + 12, 4, 0xd61f0220u);
    } else {
      const auto rip_offset = displacement(slot, thunk + thunk_size, 0);
      if (!rip_offset) return std::unexpected("ELF import thunk displacement overflows");
      // jmp qword ptr [rip + slot]; tail jump preserves the call's arguments and return address.
      image[thunk_at] = 0xff;
      image[thunk_at + 1] = 0x25;
      word(thunk_at + 2, 4, *rip_offset);
    }
    const auto rela = layout.rela + i * rela_size;
    word(rela, 8, slot);
    word(rela + 8, 8, (std::uint64_t{index} << 32) | (layout.aarch64 ? r_aarch64_glob_dat : r_x86_64_glob_dat));
  }

  auto offset = layout.table;
  const auto tag = [&](std::uint64_t type, std::uint64_t value) {
    word(offset, 8, type);
    word(offset + 8, 8, value);
    offset += dynamic_entry_size;
  };
  for (auto name : layout.needed) tag(dt_needed, name);
  tag(dt_strtab, image_base + layout.strings);
  tag(dt_strsz, layout.names.size());
  tag(dt_symtab, image_base + layout.symbols);
  tag(dt_syment, symbol_size);
  tag(dt_hash, image_base + layout.hash);
  tag(dt_rela, image_base + layout.rela);
  tag(dt_relasz, layout.rela_size_bytes());
  tag(dt_relaent, rela_size);
  tag(dt_null, 0);
  return {};
}

// Shared output uses both program headers for loaders and section headers for link editors.
enum shared_index : std::uint16_t { null_section, shared_text, shared_rodata, shared_data, shared_bss,
                                  shared_dynstr, shared_dynsym, shared_hash, shared_dynamic, shared_shstrtab,
                                  shared_section_count };

struct shared_section {
  std::string_view name;
  std::uint32_t type;
  std::uint64_t flags;
  std::uint64_t offset = 0;
  std::uint64_t size = 0;
  std::uint64_t align = 1;
  std::uint64_t entry_size = 0;
  std::uint32_t link = 0;
  std::uint32_t info = 0;
};

using shared_sections = std::array<shared_section, shared_section_count>;
using shared_inputs = std::array<std::vector<section_ref>, shared_section_count>;

constexpr std::uint16_t shared_program_count = 5;
constexpr std::uint64_t shared_headers_end = header_size + shared_program_count * program_header_size;
constexpr std::uint64_t shared_dynamic_size = 7 * dynamic_entry_size;

bytes write_shared_headers(std::span<const load_segment> loads, const shared_section& dynamic,
                           std::uint64_t section_table) {
  bytes out{0x7f, 'E', 'L', 'F', 2, 1, 1};
  out.resize(16);
  append(out, et_dyn);
  append(out, em_x86_64);
  append(out, std::uint32_t{1});    // e_version
  append(out, std::uint64_t{0});    // no entry point
  append(out, std::uint64_t{header_size});
  append(out, section_table);
  append(out, std::uint32_t{0});    // e_flags
  append(out, header_size);
  append(out, program_header_size);
  append(out, shared_program_count);
  append(out, std::uint16_t{64});   // e_shentsize
  append(out, std::uint16_t{shared_section_count});
  append(out, std::uint16_t{shared_shstrtab});
  for (const auto& segment : loads)
    write_program_header(out, pt_load, segment.flags, segment.offset, segment.offset,
                         segment.file_size, segment.memory_size, page_size);
  write_program_header(out, pt_dynamic, pf_r | pf_w, dynamic.offset, dynamic.offset, dynamic.size, dynamic.size, 8);
  write_program_header(out, pt_gnu_stack, pf_r | pf_w, 0, 0, 0, 0, 16);
  return out;
}

void write_shared_section(bytes& out, const shared_section& section, std::uint32_t name) {
  append(out, name);
  append(out, section.type);
  append(out, section.flags);
  append(out, section.flags == 0 ? std::uint64_t{0} : section.offset);
  append(out, section.offset);
  append(out, section.size);
  append(out, section.link);
  append(out, section.info);
  append(out, section.align);
  append(out, section.entry_size);
}

std::expected<shared_index, std::string> shared_section_for(const obj::object& object, const obj::section& section) {
  const auto kind = std::ranges::find_if(section_kinds, [&](const section_kind& spec) {
    return section.segment == spec.segment && section.name == spec.name;
  });
  if (kind == section_kinds.end() || kind->output == group::init_array)
    return section_error(object, section, "unsupported ELF shared output section");
  const auto flags = kind->output == group::text ? section.flags & ~instruction_flags : section.flags;
  if (flags != kind->flags) return section_error(object, section, "unsupported ELF section flags");
  if (section.is_zerofill() ? !section.bytes.empty() || !section.relocs.empty() : section.zerofill_size != 0)
    return section_error(object, section, "invalid zero-fill section contents");
  if (section.align_log2 > std::countr_zero(page_size))
    return section_error(object, section, "ELF shared output alignment exceeds one page");
  switch (kind->output) {
    case group::text: return shared_text;
    case group::read_only: return shared_rodata;
    case group::data: return shared_data;
    case group::bss: return shared_bss;
    default: std::unreachable();
  }
}

std::expected<std::vector<patch>, std::string> shared_patches(
    std::span<const obj::object> objects, const definitions& globals, const std::set<std::string_view>& hidden,
    const std::vector<std::vector<std::uint64_t>>& offsets) {
  std::vector<patch> patches;
  for (std::size_t oi = 0; oi < objects.size(); ++oi) {
    const auto& object = objects[oi];
    for (std::size_t si = 0; si < object.sections.size(); ++si) {
      const auto& section = object.sections[si];
      for (const auto& reloc : section.relocs) {
        const bool relax = reloc.kind == reloc_kind::x86_64_rex_gotpcrelx;
        if (reloc.minus || (!relax && reloc.kind != reloc_kind::x86_64_pc32 && reloc.kind != reloc_kind::x86_64_plt32))
          return section_error(object, section, "unsupported relocation for position-independent ELF shared output");
        constexpr std::size_t width = 4;
        if (reloc.offset > section.size() || width > section.size() - reloc.offset)
          return section_error(object, section, "ELF relocation is outside its section");
        if (reloc.symbol >= object.symbols.size())
          return section_error(object, section, "invalid ELF relocation symbol index");
        const auto& symbol = object.symbols[reloc.symbol];
        definition resolved{oi, &symbol};
        if (symbol.bind != binding::local) {
          const auto global = globals.find(symbol.name_view());
          if (global == globals.end()) {
            const auto name = diagnostics::linker_symbol_text(symbol.name_view(), diagnostics::CxxSymbolFormat::elf);
            return section_error(object, section, std::format("undefined symbol {}", name));
          }
          resolved = global->second;
          if (!hidden.contains(symbol.name_view()))
            return section_error(object, section,
                                 std::format("ELF shared reference to interposable symbol '{}' is unsupported",
                                             symbol.name_view()));
        }
        if (relax && !canonical_got_load(section, reloc))
          return section_error(object, section, "shared REX_GOTPCRELX requires a canonical 64-bit RIP-relative MOV");
        const auto offset = offsets[oi][si] + reloc.offset;
        const auto address = offsets[resolved.object][*resolved.symbol->section] + resolved.symbol->offset;
        const auto value = displacement(address, offset, reloc.addend);
        if (!value) return section_error(object, section, "ELF shared PC-relative relocation overflows");
        patches.push_back({offset, *value, width, {oi, si}, relax ? patch_kind::relax_got : patch_kind::ordinary,
                           symbol.name_view()});
      }
    }
  }
  std::ranges::sort(patches, {}, &patch::offset);
  const patch* previous = nullptr;
  for (const auto& p : patches) {
    if (previous && p.offset - p.prefix_size() < previous->offset + previous->width) {
      const auto& object = objects[p.source.object];
      return section_error(object, object.sections[p.source.section], "overlapping ELF relocations are unsupported");
    }
    previous = &p;
  }
  return patches;
}

// Instruction fields (Arm ARM C4.1).
std::uint32_t read_instruction(const obj::section& s, std::uint32_t at) {
  return s.bytes[at] | s.bytes[at + 1] << 8 | s.bytes[at + 2] << 16 | std::uint32_t(s.bytes[at + 3]) << 24;
}
bool is_adrp(std::uint32_t insn) { return (insn & 0x9f000000) == 0x90000000; }
bool is_add_immediate(std::uint32_t insn) { return (insn & 0x7f800000) == 0x11000000; }
bool is_load_store_unsigned_offset(std::uint32_t insn) { return (insn & 0x3b000000) == 0x39000000; }
bool is_branch(std::uint32_t insn) { return (insn & 0x7c000000) == 0x14000000; }  // B or BL
std::uint32_t load_store_scale(std::uint32_t insn) {
  const std::uint32_t size = insn >> 30;
  const bool simd = (insn >> 26) & 1, opc_high = (insn >> 23) & 1;
  return simd && opc_high && size == 0 ? 4 : size;  // a 128-bit Q register access
}

constexpr std::string_view aarch64_name(reloc_kind kind) {
  switch (kind) {
    case reloc_kind::branch26: return "R_AARCH64_CALL26/JUMP26";
    case reloc_kind::page21: return "R_AARCH64_ADR_PREL_PG_HI21";
    case reloc_kind::pageoff12: return "R_AARCH64_ADD/LDST_ABS_LO12_NC";
    case reloc_kind::got_page21: return "R_AARCH64_ADR_GOT_PAGE";
    case reloc_kind::got_pageoff12: return "R_AARCH64_LD64_GOT_LO12_NC";
    case reloc_kind::abs64: return "R_AARCH64_ABS64";
    case reloc_kind::abs32: return "R_AARCH64_ABS32";
    case reloc_kind::prel32: return "R_AARCH64_PREL32";
    case reloc_kind::prel64: return "R_AARCH64_PREL64";
    default: return {};
  }
}

// aaelf64 §5.7: the patched word at P for a relocation of `kind` whose value is `x` (S + A, or
// for the GOT kinds, GOT(S) + A). A call to an undefined weak function, `undefined_call`,
// branches to the next instruction. Returns why it cannot be represented.
std::expected<std::uint64_t, std::string_view> aarch64_patch(const obj::section& s, const obj::reloc& r,
                                                            std::uint64_t x, std::uint64_t p, bool undefined_call) {
  const auto delta = [&] { return static_cast<std::int64_t>(x - p); };
  switch (r.kind) {
    case reloc_kind::abs64: return x;
    case reloc_kind::prel64: return x - p;
    case reloc_kind::abs32: {
      const auto v = static_cast<std::int64_t>(x);
      if (v < std::numeric_limits<std::int32_t>::min() || v > std::numeric_limits<std::uint32_t>::max())
        return std::unexpected("the value does not fit in 32 bits");
      return x & 0xffffffff;
    }
    case reloc_kind::prel32: {
      const auto v = delta();
      if (v < std::numeric_limits<std::int32_t>::min() || v > std::numeric_limits<std::uint32_t>::max())
        return std::unexpected("the displacement does not fit in 32 bits");
      return static_cast<std::uint64_t>(v) & 0xffffffff;
    }
    default: break;
  }
  if (!executable(s)) return std::unexpected("an instruction relocation outside code");
  const auto insn = read_instruction(s, r.offset);
  switch (r.kind) {
    case reloc_kind::branch26: {
      if (!is_branch(insn)) return std::unexpected("the instruction is not B or BL");
      const auto d = undefined_call ? 4 : delta();
      if (d % 4 != 0 || d < -(std::int64_t{1} << 27) || d >= (std::int64_t{1} << 27))
        return std::unexpected("the branch target is out of range");
      return (insn & 0xfc000000) | (static_cast<std::uint32_t>(d >> 2) & 0x03ffffff);
    }
    case reloc_kind::page21:
    case reloc_kind::got_page21: {
      if (!is_adrp(insn)) return std::unexpected("the instruction is not ADRP");
      const auto pages = static_cast<std::int64_t>((x & ~std::uint64_t{0xfff}) - (p & ~std::uint64_t{0xfff})) >> 12;
      if (pages < -(std::int64_t{1} << 20) || pages >= (std::int64_t{1} << 20))
        return std::unexpected("the page is out of ADRP's range");
      const auto v = static_cast<std::uint32_t>(pages);
      return (insn & 0x9f00001f) | (v & 3) << 29 | ((v >> 2) & 0x7ffff) << 5;
    }
    case reloc_kind::pageoff12:
    case reloc_kind::got_pageoff12: {
      std::uint32_t scale = 0;
      if (r.kind == reloc_kind::got_pageoff12) {
        if ((insn & 0xffc00000) != 0xf9400000) return std::unexpected("the instruction is not a 64-bit LDR");
        scale = 3;
      } else if (is_load_store_unsigned_offset(insn)) {
        scale = load_store_scale(insn);
      } else if (!is_add_immediate(insn)) {
        return std::unexpected("the instruction is neither ADD nor a load or store");
      }
      const auto low = static_cast<std::uint32_t>(x & 0xfff);
      if (low % (1u << scale) != 0) return std::unexpected("the address is not aligned to the access size");
      return (insn & ~(0xfffu << 10)) | (low >> scale) << 10;
    }
    default: return std::unexpected("unsupported AArch64 ELF relocation kind");
  }
}

// Removes the sections of each group of `o` whose signature `signatures` already holds, and adds
// the signatures of the others. A symbol defined in a removed section becomes undefined if a kept
// section refers to it, and is dropped otherwise. With `keep_groups`, the kept groups stay on the
// object with renumbered members, so a later selection over the same objects finds no duplicate.
template <class Signatures>
std::expected<void, std::string> omit_duplicate_groups(obj::object& o, Signatures& signatures, bool keep_groups) {
  std::vector<std::uint8_t> omitted(o.sections.size());
  std::vector<std::uint8_t> duplicates(o.comdat_groups.size());
  bool any_omitted = false;
  for (std::size_t gi = 0; gi < o.comdat_groups.size(); ++gi) {
    const auto& group = o.comdat_groups[gi];
    const bool duplicate = !signatures.emplace(group.signature.view()).second;
    for (const auto section : group.members) {
      if (section >= omitted.size()) return object_error(o, "invalid ELF COMDAT member index");
      omitted[section] = duplicate;
    }
    duplicates[gi] = duplicate;
    any_omitted |= duplicate;
  }
  if (!any_omitted) return {};

  constexpr std::uint8_t live_use = 1, omitted_use = 2;
  std::vector<std::uint8_t> uses(o.symbols.size());
  for (std::size_t si = 0; si < o.sections.size(); ++si) {
    const auto& s = o.sections[si];
    for (const auto& r : s.relocs) {
      if (r.symbol >= uses.size()) return section_error(o, s, "invalid ELF relocation symbol index");
      uses[r.symbol] |= omitted[si] ? omitted_use : live_use;
    }
  }

  std::vector<std::uint32_t> section_indices(o.sections.size());
  std::vector<obj::section> sections;
  sections.reserve(o.sections.size());
  for (std::size_t si = 0; si < o.sections.size(); ++si) {
    if (omitted[si]) continue;
    section_indices[si] = static_cast<std::uint32_t>(sections.size());
    sections.push_back(std::move(o.sections[si]));
  }

  std::vector<std::optional<std::uint32_t>> symbol_indices(o.symbols.size());
  std::vector<obj::symbol> symbols;
  symbols.reserve(o.symbols.size());
  for (std::size_t si = 0; si < o.symbols.size(); ++si) {
    auto& s = o.symbols[si];
    if (s.section) {
      if (*s.section >= omitted.size()) return object_error(o, std::format("symbol '{}' is outside its section", s.name_view()));
      if (omitted[*s.section]) {
        if ((uses[si] & live_use) == 0) continue;
        if (s.bind == binding::local)
          return object_error(o, "ELF relocation references a local symbol in a discarded group");
        s.section.reset();
        s.offset = 0;
        s.function_size.reset();
      } else {
        s.section = section_indices[*s.section];
      }
    } else if (uses[si] == omitted_use) {
      // This final link needs no definition for a reference that only discarded bytes used.
      continue;
    }
    symbol_indices[si] = static_cast<std::uint32_t>(symbols.size());
    symbols.push_back(std::move(s));
  }
  for (auto& s : sections)
    for (auto& r : s.relocs) r.symbol = *symbol_indices[r.symbol];
  o.sections = std::move(sections);
  o.symbols = std::move(symbols);
  if (keep_groups) {
    std::vector<obj::comdat_group> kept;
    for (std::size_t gi = 0; gi < o.comdat_groups.size(); ++gi) {
      if (duplicates[gi]) continue;
      auto& group = kept.emplace_back(std::move(o.comdat_groups[gi]));
      for (auto& section : group.members) section = section_indices[section];
    }
    o.comdat_groups = std::move(kept);
  }
  return {};
}

}  // namespace

std::expected<std::vector<obj::object>, std::string> select_archive_members(std::span<const static_operand> operands) {
  // Keep symbol names and addresses stable while adding objects.
  std::deque<obj::object> objects;
  definitions globals;
  std::set<std::string_view, std::less<>> outstanding;
  std::set<std::string, std::less<>> signatures;  // of the groups kept so far
  std::deque<std::string> discarded_references;   // names `outstanding` holds from removed symbols
  std::optional<obj::target> arch;
  const auto include = [&](obj::object object, const auto& offer) -> std::expected<void, std::string> {
    if (!obj::is_elf(object.arch) || object.arch != arch.value_or(object.arch))
      return object_error(object, "expected an ELF object of the link's machine");
    arch = object.arch;
    // A reference creates archive demand even when only a discarded group made it, as in GNU ld
    // and LLD; the symbol table entry stays.
    std::vector<std::string> references;
    if (!object.comdat_groups.empty())
      for (const auto& s : object.symbols)
        if (s.bind != binding::local && !s.defined() && !s.weak) references.emplace_back(s.name_view());
    // The first group loaded with a signature wins, as in an object link. A later copy's
    // definitions must neither count as duplicates nor satisfy references.
    if (auto omitted = omit_duplicate_groups(object, signatures, true); !omitted) return omitted;
    const auto& o = objects.emplace_back(std::move(object));
    if (auto registered = register_symbols(objects, objects.size() - 1, globals); !registered) return registered;
    for (const auto& s : o.symbols) {
      if (s.bind == binding::local) continue;
      const auto name = s.name_view();
      if (s.defined()) outstanding.erase(name);
      else if (!s.weak && !globals.contains(name) && outstanding.emplace(name).second) offer(name);
    }
    for (auto& name : references) {
      if (globals.contains(name) || outstanding.contains(name)) continue;
      const std::string_view kept = discarded_references.emplace_back(std::move(name));
      outstanding.emplace(kept);
      offer(kept);
    }
    return {};
  };

  for (const auto& operand : operands) {
    if (const auto* ordinary = std::get_if<0>(&operand)) {
      if (auto added = include(ordinary->get(), [](std::string_view) {}); !added)
        return std::unexpected(added.error());
      continue;
    }
    const auto& input = std::get<1>(operand).get();
    auto archive = obj::archive::read(input.bytes(), input.name);
    if (!archive) return std::unexpected(archive.error());

    // New unresolved references can select an earlier member. Queue each indexed candidate
    // by its physical position and skip it if a preceding selection already resolved its name.
    using candidate = std::pair<std::size_t, std::string_view>;
    std::priority_queue<candidate, std::vector<candidate>, std::greater<>> candidates;
    const auto offer = [&](std::string_view name) {
      const auto [first, last] = archive->symbols.equal_range(name);
      for (auto it = first; it != last; ++it) candidates.emplace(it->second, name);
    };
    for (const auto name : outstanding) offer(name);
    std::vector<std::uint8_t> selected(archive->members.size());
    while (!candidates.empty()) {
      const auto [i, symbol] = candidates.top();
      candidates.pop();
      if (selected[i] || !outstanding.contains(symbol)) continue;
      const auto& member = archive->members[i];
      const auto name = std::format("{}({})", input.name, member.name);
      const auto data = std::span(reinterpret_cast<const std::uint8_t*>(member.data.data()), member.data.size());
      auto object = obj::elf::read_object(data, name);
      if (!object) return std::unexpected(object.error());
      if (!std::ranges::any_of(object->symbols, [&](const obj::symbol& s) {
            return s.defined() && s.bind != binding::local && s.name_view() == symbol;
          })) {
        return object_error(*object, std::format("archive index symbol '{}' is not defined by the member", symbol));
      }
      selected[i] = true;
      if (auto added = include(std::move(*object), offer); !added)
        return std::unexpected(added.error());
    }
  }
  return std::vector<obj::object>(std::make_move_iterator(objects.begin()), std::make_move_iterator(objects.end()));
}

std::expected<void, std::string> select_comdat_groups(std::span<obj::object> objects, bool dynamic) {
  std::set<std::string_view> signatures;
  for (auto& o : objects) {
    if (o.comdat_groups.empty()) continue;
    if (dynamic) return object_error(o, "ELF COMDAT groups are unsupported in dynamic links");
    if (auto omitted = omit_duplicate_groups(o, signatures, false); !omitted) return omitted;
  }
  // The signature registry refers to the input objects until selection is complete.
  for (auto& o : objects) o.comdat_groups.clear();
  return {};
}

std::expected<bytes, ycxx::link::error> link_with_details(
    std::span<const obj::object> objects, std::string_view entry, const dynamic_options* dynamic,
    std::optional<obj::object> startup) {
  if (dynamic) {
    if (!dynamic->interpreter.starts_with('/') || dynamic->interpreter.contains('\0'))
      return std::unexpected("ELF dynamic linking requires an absolute interpreter path");
    if (dynamic->libraries.empty()) return std::unexpected("ELF dynamic linking requires an explicit shared object");
    std::set<std::string_view> sonames;
    const auto machine = !objects.empty() && objects.front().arch == obj::target::aarch64_linux ? em_aarch64 : em_x86_64;
    for (const auto& library : dynamic->libraries) {
      if (library.machine != machine)
        return std::unexpected(std::format("{}: expected an ELF shared object of the link's machine", library.name));
      if (library.soname.empty() || library.soname.contains('/') || library.soname.contains('\0'))
        return std::unexpected(std::format("{}: invalid ELF shared object SONAME", library.name));
      if (!sonames.insert(library.soname).second)
        return std::unexpected(std::format("{}: duplicate ELF shared object SONAME '{}'", library.name, library.soname));
    }
  }

  // The AMD64 psABI keeps only features claimed by every participating relocatable object.
  // Archive selection has already decoded the participating members and validated their notes.
  std::uint32_t feature_1_and = objects.empty() ? 0 : ~std::uint32_t{0};
  for (const auto& object : objects) {
    if (dynamic && object.elf_x86_feature_1_and)
      return object_error(object, "ELF GNU property notes are unsupported in dynamic links");
    feature_1_and &= object.elf_x86_feature_1_and.value_or(0);
  }
  if (feature_1_and != 0)
    return std::unexpected(std::format("nonzero ELF GNU property FEATURE_1_AND result {:#x} is unsupported",
                                       feature_1_and));

  std::vector<obj::object> with_startup;
  if (startup) {
    with_startup.assign(objects.begin(), objects.end());
    with_startup.push_back(std::move(*startup));
    objects = with_startup;
  }
  const auto arch = objects.empty() ? obj::target::x86_64_linux : objects.front().arch;
  const bool aarch64 = arch == obj::target::aarch64_linux;

  std::array<std::vector<section_ref>, std::to_underlying(group::count)> sections;
  definitions globals;
  for (std::size_t oi = 0; oi < objects.size(); ++oi) {
    const auto& o = objects[oi];
    if (!obj::is_elf(o.arch) || o.arch != arch)
      return object_error(o, aarch64 ? "expected an AArch64 Linux object" : "expected an x86-64 Linux object");
    if (!o.comdat_groups.empty()) return object_error(o, "select ELF COMDAT groups before layout");
    // A handler needs the C++ runtime's catch routines, which a static link does not have.
    if (!dynamic && std::ranges::any_of(o.symbols, [](const obj::symbol& s) {
          return !s.defined() && s.name_view() == "__cxa_begin_catch";
        }))
      return object_error(o, "native ELF linking of exception handlers is unsupported");
    for (std::size_t si = 0; si < o.sections.size(); ++si) {
      const auto& s = o.sections[si];
      // Linux objects describe their frames, and a frame an exception may not leave has an LSDA
      // (#1991, #1931): its tables are kept as read-only data, as `.eh_frame` is.
      if (s.is_gcc_except_table() && dynamic)
        return section_error(o, s, "native ELF linking of exception handlers is unsupported");
      const auto found = std::ranges::find_if(section_kinds, [&](const section_kind& k) {
        return s.segment == k.segment && s.name == k.name;
      });
      const section_kind* kind = s.is_gcc_except_table() ? &exception_tables
                                 : found == section_kinds.end() ? nullptr : &*found;
      if (!kind) return section_error(o, s, "unsupported ELF section");
      const auto flags = kind->output == group::text ? s.flags & ~instruction_flags : s.flags;
      if (flags != kind->flags) return section_error(o, s, "unsupported ELF section flags");
      if (s.is_zerofill() ? !s.bytes.empty() || !s.relocs.empty() : s.zerofill_size != 0) {
        return section_error(o, s, "invalid zero-fill section contents");
      }
      if (s.align_log2 > max_align_log2) return section_error(o, s, "section alignment exceeds 4 MiB");
      if (kind->output == group::init_array) {
        if (s.align_log2 != 3 || s.size() % 8 != 0)
          return section_error(o, s, "invalid .init_array alignment or size");
        if (s.relocs.size() != s.size() / 8)
          return section_error(o, s, ".init_array requires one relocation per slot");
      }
      // An AArch64 GOT access of a definition becomes a direct address, as in a static link; one of
      // an import is refused below.
      if (dynamic && !aarch64) {
        for (const auto& r : s.relocs) {
          if (!is_got_address(r.kind)) continue;
          if (r.symbol >= o.symbols.size()) return section_error(o, s, "invalid ELF relocation symbol index");
          return section_error(o, s, std::format("native dynamic ELF GOT address for '{}' is unsupported",
                                                  o.symbols[r.symbol].name_view()));
        }
      }
      sections[std::to_underlying(kind->output)].push_back({oi, si});
    }
    if (auto registered = register_symbols(objects, oi, globals); !registered)
      return std::unexpected(registered.error());
  }

  const auto missing_definition = [](const obj::object& object, std::string_view name) {
    auto legacy = object_error(object, std::format("undefined symbol {}",
                                                   diagnostics::linker_symbol_text(name, diagnostics::CxxSymbolFormat::elf)));
    return std::unexpected(ycxx::link::error{std::move(legacy).error(),
                                            undefined_symbol{std::string(name), object.name, object.arch}});
  };
  import_indices imports;
  for (const auto& o : objects) {
    for (const auto& s : o.symbols) {
      const auto name = s.name_view();
      if (s.defined() || s.weak || globals.contains(name)) continue;
      // Without the C++ runtime there is no unwinder to call a personality routine: a frame's
      // personality cell holds zero, as an undefined weak reference would (#1991). Landing pads
      // still need `_Unwind_Resume`.
      if (!dynamic && name == "__gxx_personality_v0") continue;
      if (!dynamic && name == "_Unwind_Resume")
        return object_error(o, "undefined symbol '_Unwind_Resume': exception landing pads need the C++ runtime's "
                               "unwinder; compile freestanding code with -fno-exceptions");
      if (!dynamic || s.bind != binding::global) return missing_definition(o, name);
      if (imports.contains(name)) continue;
      const auto* provider = provided_symbol(*dynamic, name);
      if (!provider) return missing_definition(o, name);
      if (!provider->supported_function)
        return object_error(o, std::format("unsupported ELF import '{}': expected a default-visible global function", name));
      imports.try_emplace(name);
    }
  }
  // This link exports nothing, so a library's own undefined names must come from the other
  // libraries: the loader would not bind them to the executable's definitions.
  if (dynamic) {
    for (const auto& library : dynamic->libraries) {
      for (const auto& name : library.strong_imports) {
        if (provided_symbol(*dynamic, name)) continue;
        const auto symbol = diagnostics::linker_symbol_text(name, diagnostics::CxxSymbolFormat::elf);
        if (globals.contains(name))
          return std::unexpected(std::format("{}: undefined symbol {} is defined by the executable, which an explicit "
                                             "dynamic link does not export", library.name, symbol));
        return std::unexpected(std::format("{}: undefined symbol {}", library.name, symbol));
      }
    }
  }

  const auto start = globals.find(entry);
  if (start == globals.end()) return std::unexpected(std::format("ELF entry symbol '{}' is undefined", entry));
  const auto& entry_section = objects[start->second.object].sections[*start->second.symbol->section];
  if (!executable(entry_section) || start->second.symbol->offset == entry_section.size()) {
    return std::unexpected(std::format("ELF entry symbol '{}' is not inside executable code", entry));
  }

  auto resolve = [&](std::size_t oi, const obj::symbol& s) -> std::optional<definition> {
    if (s.bind == binding::local) return definition{oi, &s};
    const auto global = globals.find(s.name_view());
    if (global == globals.end()) return std::nullopt;
    return global->second;
  };

  std::map<got_key, got_slot> got_slots;
  if (!dynamic) {
    for (std::size_t oi = 0; oi < objects.size(); ++oi) {
      const auto& o = objects[oi];
      for (const auto& s : o.sections) {
        for (const auto& r : s.relocs) {
          if (!is_got_address(r.kind)) continue;
          if (r.symbol >= o.symbols.size()) return section_error(o, s, "invalid ELF relocation symbol index");
          const auto& symbol = o.symbols[r.symbol];
          // The undefined-symbol scan has already rejected missing strong definitions. A relaxable
          // x86-64 load, or any AArch64 GOT access (#2022), needs a slot only for an undefined weak
          // symbol.
          const bool always = r.kind != reloc_kind::x86_64_rex_gotpcrelx && !aarch64;
          if (!always && (symbol.defined() || !symbol.weak)) continue;
          const auto def = resolve(oi, symbol);
          if (always || !def)
            got_slots.try_emplace(slot_key(oi, r.symbol, symbol), got_slot{got_slots.size(), def});
        }
      }
    }
  }

  const auto& bss = sections[std::to_underlying(group::bss)];
  const auto& init_array = sections[std::to_underlying(group::init_array)];
  const bool has_read_only = !sections[std::to_underlying(group::read_only)].empty() ||
                             !init_array.empty() || !got_slots.empty();
  const bool has_data = !sections[std::to_underlying(group::data)].empty() || !bss.empty();
  // Both layouts have RX and GNU_STACK. Dynamic links always have R, RW, PHDR, INTERP and DYNAMIC.
  const auto program_count = static_cast<std::uint16_t>(dynamic ? 7 : 2 + has_read_only + has_data);
  const std::uint64_t headers_end = header_size + program_count * program_header_size;
  std::uint64_t file_end = headers_end;
  std::uint64_t got_start = 0;
  std::optional<dynamic_layout> layout;
  if (dynamic) {
    auto metadata = layout_dynamic(*dynamic, imports, headers_end);
    if (!metadata) return std::unexpected(metadata.error());
    layout.emplace(std::move(*metadata));
    file_end = layout->read_only_end;
  }

  std::vector<std::vector<std::uint64_t>> offsets;
  offsets.reserve(objects.size());
  for (const auto& o : objects) offsets.emplace_back(o.sections.size());
  auto place = [&](std::span<const section_ref> inputs, std::uint64_t offset) -> std::expected<std::uint64_t, std::string> {
    for (const auto [oi, si] : inputs) {
      const auto& s = objects[oi].sections[si];
      offset = align_up(offset, std::uint64_t{1} << s.align_log2);
      if (offset > image_size_limit || s.size() > image_size_limit - offset) {
        return section_error(objects[oi], s, "section exceeds the ELF image address limit");
      }
      offsets[oi][si] = offset;
      offset += s.size();
    }
    return offset;
  };

  // Permissions are set per page. Put zero-filled contributions last in the final segment,
  // where p_memsz can include both their alignment padding and their bytes without file space.
  constexpr auto text = std::pair{group::text, pf_r | pf_x};
  constexpr auto read_only = std::pair{group::read_only, pf_r};
  constexpr auto data = std::pair{group::data, pf_r | pf_w};
  const auto load_groups = dynamic ? std::array{read_only, text, data} : std::array{text, read_only, data};
  std::vector<load_segment> loads;
  // Each input section's address bias, its segment's (AArch64). Addresses are given by section,
  // never by file offset: a symbol at the end of a section that ends where the next segment's
  // file bytes start belongs to its own segment.
  std::vector<std::vector<std::uint64_t>> biases;
  biases.reserve(objects.size());
  for (const auto& o : objects) biases.emplace_back(o.sections.size());
  std::uint64_t got_bias = 0;
  for (const auto& [kind, flags] : load_groups) {
    if (!dynamic && ((kind == group::read_only && !has_read_only) || (kind == group::data && !has_data))) continue;
    const auto begin = loads.empty() ? 0 : align_up(file_end, page_size);
    auto input_begin = loads.empty() ? file_end : begin;
    if (layout && kind == group::data) {
      layout->table = begin;
      layout->slots = begin + layout->table_size();
      input_begin = layout->slots + imports.size() * slot_size;
    }
    if (kind == group::read_only && !got_slots.empty()) {
      got_start = align_up(input_begin, slot_size);
      if (got_start > image_size_limit || got_slots.size() > (image_size_limit - got_start) / slot_size)
        return std::unexpected("ELF static GOT exceeds the image address limit");
      input_begin = got_start + got_slots.size() * slot_size;
    }
    auto initialized = place(sections[std::to_underlying(kind)], input_begin);
    if (!initialized) return std::unexpected(initialized.error());
    if (layout && kind == group::text) {
      layout->aarch64 = aarch64;
      layout->thunks = align_up(*initialized, aarch64 ? 4 : 1);
      *initialized = layout->thunks + imports.size() * layout->thunk_bytes();
    }
    if (*initialized > image_size_limit) return std::unexpected("ELF load segment exceeds the image address limit");
    // The table is fixed at link time. Each contribution has 8-byte alignment and an integral
    // number of slots, so only the first can need padding. Startup's empty contribution is last.
    if (kind == group::read_only) initialized = place(init_array, *initialized);
    if (!initialized) return std::unexpected(initialized.error());
    const auto memory = kind == group::data ? place(bss, *initialized) : initialized;
    if (!memory) return std::unexpected(memory.error());
    file_end = *initialized;
    std::uint64_t bias = 0;
    if (aarch64 && !loads.empty()) {
      // Past the largest page that holds the previous segment's last byte, keeping the bias a
      // multiple of the largest page.
      const auto& last = loads.back();
      const auto previous_end = align_up(image_base + last.offset + last.bias + last.memory_size, aarch64_max_page);
      bias = last.bias;
      if (image_base + begin + bias < previous_end) bias += align_up(previous_end - (image_base + begin + bias), aarch64_max_page);
      if (*memory + bias > image_size_limit) return std::unexpected("ELF load segment exceeds the image address limit");
    }
    loads.push_back({flags, begin, file_end - begin, *memory - begin, bias});
    if (layout && kind == group::text) layout->text_bias = bias;
    if (layout && kind == group::data) layout->data_bias = bias;
    auto in_segment = [&](std::span<const section_ref> inputs) {
      for (const auto [oi, si] : inputs) biases[oi][si] = bias;
    };
    in_segment(sections[std::to_underlying(kind)]);
    if (kind == group::read_only) {
      in_segment(init_array);
      got_bias = bias;
    }
    if (kind == group::data) in_segment(bss);
  }

  auto section_address = [&](std::size_t oi, std::size_t si) { return image_base + offsets[oi][si] + biases[oi][si]; };
  auto address = [&](definition d) { return section_address(d.object, *d.symbol->section) + d.symbol->offset; };
  auto got_address = [&](std::size_t index) { return image_base + got_start + got_bias + index * slot_size; };

  std::vector<patch> patches;
  std::vector<std::uint8_t> import_has_call(imports.size());
  for (std::size_t oi = 0; oi < objects.size(); ++oi) {
    const auto& o = objects[oi];
    for (std::size_t si = 0; si < o.sections.size(); ++si) {
      const auto& s = o.sections[si];
      const bool is_init_array = s.is_init_array();
      for (const auto& r : s.relocs) {
        if (aarch64) {
          if (r.minus) return section_error(o, s, "ELF symbol-difference relocations are unsupported");
          const auto relocation = aarch64_name(r.kind);
          if (relocation.empty()) return section_error(o, s, "unsupported AArch64 ELF relocation kind");
          if (is_init_array && (r.kind != reloc_kind::abs64 || r.offset % 8 != 0))
            return section_error(o, s, ".init_array requires an aligned R_AARCH64_ABS64 relocation per slot");
          const std::size_t width = obj::reloc_width(r.kind);
          if (r.offset > s.size() || width > s.size() - r.offset || s.is_zerofill())
            return section_error(o, s, "ELF relocation is outside its section");
          if (r.symbol >= o.symbols.size()) return section_error(o, s, "invalid ELF relocation symbol index");
          const auto offset = offsets[oi][si] + r.offset;
          const auto& symbol = o.symbols[r.symbol];
          const auto name = symbol.name_view();
          const auto def = resolve(oi, symbol);
          if (is_init_array && !def) return section_error(o, s, ".init_array relocation has no defined target");
          const auto imported = def ? imports.end() : imports.find(name);
          if (!def && imported == imports.end() && dynamic && symbol.weak && symbol.bind == binding::global &&
              provided_symbol(*dynamic, name))
            return section_error(o, s, std::format("weak ELF import '{}' is unsupported", name));
          if (imported != imports.end() && r.kind != reloc_kind::branch26)
            return section_error(o, s, std::format("ELF import '{}' requires a direct call with R_AARCH64_CALL26", name));
          // An undefined weak symbol without a definition has value zero (ELF gABI, Symbol Binding).
          auto target = def ? address(*def) : 0;
          if (imported != imports.end()) {
            import_has_call[imported->second] = 1;
            target = layout->thunk_address(imported->second);
          }
          auto relaxed = std::optional<std::uint32_t>{};
          if (is_got_address(r.kind) && def) {
            // A definition's GOT access is relaxed to its own address (#2022): ADRP of its page,
            // and LDR Xt, [Xn, #slot] becomes ADD Xt, Xn, #:lo12:symbol (Arm ARM C6.2.4, C6.2.132).
            if (r.kind == reloc_kind::got_pageoff12) {
              const auto insn = read_instruction(s, r.offset);
              if ((insn & 0xffc00000) != 0xf9400000 || (insn & 0x1f) == 31)
                return section_error(o, s, std::format("{} for '{}' at {:#x}: the instruction is not a 64-bit LDR",
                                                       relocation, name, r.offset));
              relaxed = 0x91000000u | (insn & 0x3ffu) |
                        static_cast<std::uint32_t>((target + static_cast<std::uint64_t>(r.addend)) & 0xfff) << 10;
            }
          } else if (is_got_address(r.kind)) {
            if (dynamic)
              return section_error(o, s, std::format("native dynamic ELF GOT address for '{}' is unsupported", name));
            // aaelf64 gives a GOT relocation GDAT(S + A), a slot per symbol and addend. GCC and
            // ycxx emit A = 0, the only form slots keyed by symbol hold.
            if (r.addend != 0)
              return section_error(o, s, std::format("{} for '{}' with a nonzero addend is unsupported", relocation, name));
            target = got_address(got_slots.at(slot_key(oi, r.symbol, symbol)).index);
          }
          const bool undefined_call = !def && imported == imports.end() && r.kind == reloc_kind::branch26;
          auto value = relaxed ? std::expected<std::uint64_t, std::string_view>(*relaxed)
                               : aarch64_patch(s, r, target + static_cast<std::uint64_t>(r.addend),
                                               section_address(oi, si) + r.offset, undefined_call);
          if (!value)
            return section_error(o, s, std::format("{} for '{}' at {:#x}: {}", relocation, name, r.offset, value.error()));
          patches.push_back({offset, *value, width, {oi, si}, patch_kind::ordinary, name});
          continue;
        }
        const bool wide_absolute = r.kind == reloc_kind::abs64;
        const bool signed_absolute = r.kind == reloc_kind::abs32;
        const bool unsigned_absolute = r.kind == reloc_kind::x86_64_32;
        const bool got_load = r.kind == reloc_kind::x86_64_rex_gotpcrelx;
        const bool plain_got = r.kind == reloc_kind::got_rel32;
        if (r.minus) return section_error(o, s, "ELF symbol-difference relocations are unsupported");
        if (!wide_absolute && !signed_absolute && !unsigned_absolute && !got_load && !plain_got &&
            r.kind != reloc_kind::x86_64_pc32 && r.kind != reloc_kind::x86_64_plt32) {
          return section_error(o, s, "unsupported x86-64 ELF relocation kind");
        }
        if (is_init_array && (!wide_absolute || r.offset % 8 != 0))
          return section_error(o, s, ".init_array requires an aligned R_X86_64_64 relocation per slot");
        const std::size_t width = wide_absolute ? 8 : 4;
        if (r.offset > s.size() || width > s.size() - r.offset) {
          return section_error(o, s, "ELF relocation is outside its section");
        }
        if (r.symbol >= o.symbols.size()) return section_error(o, s, "invalid ELF relocation symbol index");
        const auto offset = offsets[oi][si] + r.offset;
        const auto& symbol = o.symbols[r.symbol];
        const auto name = symbol.name_view();
        const auto def = resolve(oi, symbol);
        if (got_load && !canonical_got_load(s, r))
          return section_error(o, s, std::format("R_X86_64_REX_GOTPCRELX for '{}' requires a canonical "
                                                  "64-bit RIP-relative MOV with addend -4", name));
        const auto imported = def ? imports.end() : imports.find(name);
        if (!def && imported == imports.end() && dynamic && symbol.weak && symbol.bind == binding::global &&
            provided_symbol(*dynamic, name))
          return section_error(o, s, std::format("weak ELF import '{}' is unsupported", name));
        if (imported != imports.end() &&
            (r.kind != reloc_kind::x86_64_plt32 || r.addend != -4 || symbol.bind != binding::global ||
             !executable(s) || r.offset == 0 || s.bytes[r.offset - 1] != 0xe8))
          return section_error(o, s, std::format("ELF import '{}' requires a direct call with R_X86_64_PLT32", name));
        if (is_init_array) {
          if (!def) return section_error(o, s, ".init_array relocation has no defined target");
          const auto& code = objects[def->object].sections[*def->symbol->section];
          // Image layout has bounded both offsets. Compare the signed addend before adding it.
          const auto symbol_offset = static_cast<std::int64_t>(def->symbol->offset);
          const auto size = static_cast<std::int64_t>(code.size());
          if (!executable(code) || r.addend < -symbol_offset || r.addend >= size - symbol_offset)
            return section_error(o, s, ".init_array relocation target is outside its executable input section");
        }
        // An undefined weak symbol without a definition has value zero (ELF gABI, Symbol Binding).
        auto target = def ? address(*def) : 0;
        if (plain_got || (got_load && !def)) {
          const auto& slot = got_slots.at(slot_key(oi, r.symbol, symbol));
          target = got_address(slot.index);
        }
        if (imported != imports.end()) {
          const auto index = imported->second;
          import_has_call[index] = 1;
          target = layout->thunk_address(index);
        }
        auto value = target + static_cast<std::uint64_t>(r.addend);  // R_X86_64_64: S + A modulo 2^64
        if (unsigned_absolute) {
          // AMD64 psABI §4.4.1: zero-extension must recover S + A. With S below
          // 2^47 and a signed 64-bit addend, negative sums wrap above UINT32_MAX.
          if (value > std::numeric_limits<std::uint32_t>::max())
            return section_error(o, s, std::format("R_X86_64_32 overflows for '{}'", name));
        } else if (!wide_absolute) {
          // AMD64 psABI §4.4.1: R_X86_64_32S must sign-extend to S + A.
          // Use the same checked signed field as PC32, with no place subtraction.
          const auto place = signed_absolute ? 0 : section_address(oi, si) + r.offset;
          const auto delta = displacement(target, place, r.addend);
          if (!delta) {
            if (signed_absolute)
              return section_error(o, s, std::format("R_X86_64_32S overflows for '{}'", name));
            const auto kind = got_load ? "R_X86_64_REX_GOTPCRELX"
                            : plain_got ? "R_X86_64_GOTPCREL"
                            : r.kind == reloc_kind::x86_64_pc32 ? "R_X86_64_PC32" : "R_X86_64_PLT32";
            return section_error(o, s, std::format("{} displacement overflows for '{}'", kind, name));
          }
          value = *delta;
        }
        const auto kind = got_load ? (def ? patch_kind::relax_got : patch_kind::got_load)
                        : imported != imports.end() ? patch_kind::import_call : patch_kind::ordinary;
        patches.push_back({offset, value, width, {oi, si}, kind, name});
      }
    }
  }
  for (const auto& [name, index] : imports) {
    if (!import_has_call[index])
      return std::unexpected(std::format("ELF import '{}' has no direct call reference", name));
  }
  std::ranges::stable_sort(patches, {}, &patch::offset);
  const patch* previous = nullptr;
  for (const auto& p : patches) {
    // Protect the opcode of an imported call and the full canonical GOT load.
    if (previous && p.offset - p.prefix_size() < previous->offset + previous->width) {
      const auto* got = p.is_got_load() ? &p : previous->is_got_load() ? previous : nullptr;
      if (got) {
        const auto& o = objects[got->source.object];
        return section_error(o, o.sections[got->source.section],
                             std::format("overlapping ELF relocations are unsupported for R_X86_64_REX_GOTPCRELX of '{}'",
                                         got->symbol));
      }
      const auto& o = objects[p.source.object];
      return section_error(o, o.sections[p.source.section], "overlapping ELF relocations are unsupported");
    }
    previous = &p;
  }

  auto image = write_headers(aarch64 ? em_aarch64 : em_x86_64, address(start->second), program_count, loads,
                             layout ? &*layout : nullptr,
                             dynamic ? dynamic->interpreter.size() + 1 : 0);
  if (file_end > image.max_size()) return std::unexpected("ELF image exceeds the maximum file buffer size");
  image.resize(file_end);
  for (std::size_t oi = 0; oi < objects.size(); ++oi) {
    const auto& o = objects[oi];
    for (std::size_t si = 0; si < o.sections.size(); ++si) {
      const auto& s = o.sections[si];
      if (!s.bytes.empty()) std::ranges::copy(s.bytes, image.data() + offsets[oi][si]);
    }
  }
  for (const auto& p : patches) {
    if (p.kind == patch_kind::relax_got) image[p.offset - 2] = 0x8d;  // MOV -> LEA
    write_word(std::span(image).subspan(p.offset, p.width), p.value);
  }
  for (const auto& [key, slot] : got_slots) {
    const auto offset = got_start + slot.index * slot_size;
    write_word(std::span(image).subspan(offset, slot_size), slot.target ? address(*slot.target) : 0);
  }
  if (layout) {
    auto written = write_dynamic(image, *layout, *dynamic);
    if (!written) return std::unexpected(written.error());
  }
  return image;
}

std::expected<bytes, std::string> link(std::span<const obj::object> objects, std::string_view entry,
                                     const dynamic_options* dynamic, std::optional<obj::object> startup) {
  return link_with_details(objects, entry, dynamic, std::move(startup)).transform_error([](ycxx::link::error error) {
    return std::move(error.message);
  });
}

std::expected<bytes, std::string> link_shared(std::span<const obj::object> objects, std::string_view soname) {
  if (soname.empty() || soname.contains('/') || soname.contains('\0') ||
      soname.size() >= std::numeric_limits<std::uint32_t>::max() - 1)
    return std::unexpected("ELF shared output needs a nonempty, slash-free SONAME");

  shared_inputs inputs;
  definitions globals;
  std::set<std::string_view> hidden;
  std::vector<std::vector<std::uint64_t>> offsets;
  offsets.reserve(objects.size());
  for (std::size_t oi = 0; oi < objects.size(); ++oi) {
    const auto& object = objects[oi];
    if (object.arch != obj::target::x86_64_linux) return object_error(object, "expected an x86-64 Linux object");
    if (object.elf_x86_feature_1_and)
      return object_error(object, "ELF GNU property notes are unsupported in shared links");
    if (!object.comdat_groups.empty()) return object_error(object, "select ELF COMDAT groups before layout");
    offsets.emplace_back(object.sections.size());
    for (std::size_t si = 0; si < object.sections.size(); ++si) {
      auto index = shared_section_for(object, object.sections[si]);
      if (!index) return std::unexpected(index.error());
      inputs[*index].push_back({oi, si});
    }
    if (auto result = register_symbols(objects, oi, globals); !result) return std::unexpected(result.error());
    for (const auto& symbol : object.symbols)
      if (symbol.bind == binding::hidden) hidden.insert(symbol.name_view());
  }
  // ELF visibility follows the most constraining declaration, even a reference in another object.
  for (const auto& object : objects)
    for (const auto& symbol : object.symbols)
      if (symbol.bind != binding::local && !symbol.defined() && !symbol.weak &&
          hidden.contains(symbol.name_view()) && !globals.contains(symbol.name_view()))
        return object_error(object, std::format("undefined hidden symbol '{}'", symbol.name_view()));

  constexpr std::uint32_t sht_progbits = 1, sht_strtab = 3, sht_hash = 5, sht_dynamic = 6,
                          sht_nobits = 8, sht_dynsym = 11;
  constexpr std::uint64_t shf_write = 1, shf_alloc = 2, shf_exec = 4;
  shared_sections sections{{
      {.name = "", .type = 0, .flags = 0, .align = 0},
      {".text", sht_progbits, shf_alloc | shf_exec},
      {".rodata", sht_progbits, shf_alloc},
      {".data", sht_progbits, shf_alloc | shf_write},
      {".bss", sht_nobits, shf_alloc | shf_write},
      {".dynstr", sht_strtab, shf_alloc},
      {.name = ".dynsym", .type = sht_dynsym, .flags = shf_alloc,
       .align = 8, .entry_size = symbol_size, .link = shared_dynstr, .info = 1},
      {.name = ".hash", .type = sht_hash, .flags = shf_alloc, .align = 4, .entry_size = 4, .link = shared_dynsym},
      {.name = ".dynamic", .type = sht_dynamic, .flags = shf_alloc | shf_write, .size = shared_dynamic_size,
       .align = 8, .entry_size = dynamic_entry_size, .link = shared_dynstr},
      {".shstrtab", sht_strtab, 0},
  }};

  struct shared_export { std::uint32_t name; definition def; };
  std::vector<shared_export> exports;
  bytes dynstr{0};
  constexpr std::uint32_t soname_offset = 1;
  dynstr.append_range(soname);
  dynstr.push_back(0);
  for (const auto& [name, def] : globals) {
    const auto& symbol = *def.symbol;
    if (hidden.contains(name)) continue;
    const auto& object = objects[def.object];
    const auto& section = object.sections[*symbol.section];
    if (symbol.weak || !symbol.function_size || !executable(section) ||
        std::max<std::uint64_t>(*symbol.function_size, 1) > section.size() - symbol.offset)
      return object_error(object, std::format("ELF shared export '{}' must be a strong function in executable code", name));
    if (name.size() >= std::numeric_limits<std::uint32_t>::max() - dynstr.size())
      return std::unexpected("ELF shared output symbol names exceed the string table limit");
    exports.push_back({static_cast<std::uint32_t>(dynstr.size()), def});
    dynstr.append_range(name);
    dynstr.push_back(0);
  }

  const auto symbol_count = static_cast<std::uint32_t>(exports.size() + 1);
  sections[shared_dynstr].size = dynstr.size();
  sections[shared_dynsym].size = symbol_count * symbol_size;
  sections[shared_hash].size = (std::uint64_t{symbol_count} + 3) * 4;

  const auto place = [&](shared_index index, std::uint64_t start) -> std::expected<std::uint64_t, std::string> {
    auto& section = sections[index];
    for (const auto [oi, si] : inputs[index])
      section.align = std::max(section.align, std::uint64_t{1} << objects[oi].sections[si].align_log2);
    section.offset = align_up(start, section.align);
    auto next = section.offset + section.size;
    for (const auto [oi, si] : inputs[index]) {
      const auto& input = objects[oi].sections[si];
      next = align_up(next, std::uint64_t{1} << input.align_log2);
      if (next > image_size_limit || input.size() > image_size_limit - next)
        return section_error(objects[oi], input, "section exceeds the ELF image address limit");
      offsets[oi][si] = next;
      next += input.size();
    }
    section.size = next - section.offset;
    return next;
  };

  auto readable_end = place(shared_dynstr, shared_headers_end);
  for (auto section : {shared_dynsym, shared_hash, shared_rodata}) {
    if (!readable_end) return std::unexpected(readable_end.error());
    readable_end = place(section, *readable_end);
  }
  if (!readable_end) return std::unexpected(readable_end.error());
  const auto code_start = align_up(*readable_end, page_size);
  const auto code_end = place(shared_text, code_start);
  if (!code_end) return std::unexpected(code_end.error());
  const auto data_start = align_up(std::max(*code_end, code_start + 1), page_size);
  const auto dynamic_end = place(shared_dynamic, data_start);
  if (!dynamic_end) return std::unexpected(dynamic_end.error());
  const auto data_end = place(shared_data, *dynamic_end);
  if (!data_end) return std::unexpected(data_end.error());
  const auto memory_end = place(shared_bss, *data_end);
  if (!memory_end) return std::unexpected(memory_end.error());

  const auto patches = shared_patches(objects, globals, hidden, offsets);
  if (!patches) return std::unexpected(patches.error());
  const std::array loads{
      load_segment{pf_r, 0, *readable_end, *readable_end},
      load_segment{pf_r | pf_x, code_start, *code_end - code_start, *code_end - code_start},
      load_segment{pf_r | pf_w, data_start, *data_end - data_start, *memory_end - data_start},
  };

  bytes section_names;
  std::array<std::uint32_t, shared_section_count> name_offsets{};
  for (std::size_t i = 0; i < sections.size(); ++i) {
    name_offsets[i] = static_cast<std::uint32_t>(section_names.size());
    section_names.append_range(sections[i].name);
    section_names.push_back(0);
  }
  sections[shared_shstrtab].offset = *data_end;
  sections[shared_shstrtab].size = section_names.size();
  const auto section_table = align_up(*data_end + section_names.size(), 8);
  auto image = write_shared_headers(loads, sections[shared_dynamic], section_table);
  if (section_table > image.max_size() - sections.size() * 64)
    return std::unexpected("ELF shared output exceeds the maximum file buffer size");
  image.resize(section_table);
  for (std::size_t oi = 0; oi < objects.size(); ++oi) {
    for (std::size_t si = 0; si < objects[oi].sections.size(); ++si) {
      const auto& input = objects[oi].sections[si];
      if (!input.bytes.empty()) std::ranges::copy(input.bytes, image.data() + offsets[oi][si]);
    }
  }
  const auto word = [&](std::uint64_t offset, std::size_t width, std::uint64_t value) {
    write_word(std::span(image).subspan(offset, width), value);
  };
  for (const auto& p : *patches) {
    if (p.kind == patch_kind::relax_got) image[p.offset - 2] = 0x8d;  // MOV -> LEA
    word(p.offset, p.width, p.value);
  }

  const auto hash = sections[shared_hash].offset;
  word(hash, 4, 1);  // All symbols hash into the same bucket.
  word(hash + 4, 4, symbol_count);
  if (!exports.empty()) word(hash + 8, 4, 1);
  for (std::size_t i = 0; i < exports.size(); ++i) {
    const auto& item = exports[i];
    const auto& def = item.def;
    const auto st = sections[shared_dynsym].offset + (i + 1) * symbol_size;
    word(st, 4, item.name);
    word(st + 4, 1, 0x12);  // STB_GLOBAL / STT_FUNC
    word(st + 6, 2, shared_text);
    word(st + 8, 8, offsets[def.object][*def.symbol->section] + def.symbol->offset);
    word(st + 16, 8, *def.symbol->function_size);
    if (i + 1 < exports.size()) word(hash + 12 + (i + 1) * 4, 4, i + 2);
  }
  auto dynamic = sections[shared_dynamic].offset;
  const auto tag = [&](std::uint64_t kind, std::uint64_t value) {
    word(dynamic, 8, kind);
    word(dynamic + 8, 8, value);
    dynamic += dynamic_entry_size;
  };
  constexpr std::uint64_t dt_soname = 14;
  tag(dt_strtab, sections[shared_dynstr].offset);
  tag(dt_strsz, dynstr.size());
  tag(dt_symtab, sections[shared_dynsym].offset);
  tag(dt_syment, symbol_size);
  tag(dt_hash, hash);
  tag(dt_soname, soname_offset);
  tag(dt_null, 0);
  std::ranges::copy(dynstr, image.data() + sections[shared_dynstr].offset);
  std::ranges::copy(section_names, image.data() + sections[shared_shstrtab].offset);
  for (std::size_t i = 0; i < sections.size(); ++i) write_shared_section(image, sections[i], name_offsets[i]);
  return image;
}

}  // namespace ycxx::link::elf
