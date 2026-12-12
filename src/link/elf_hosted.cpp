// The hosted Linux executable linker for x86-64 (#390) and AArch64 (#1991), from the ELF gABI,
// the System V AMD64 psABI, ELF for the Arm 64-bit Architecture (aaelf64), the LSB
// symbol-versioning rules and the GNU exception-frame header format. See
// docs/design/linux-hosted-link.md.
module ycxx.link.elf.hosted;

import std;
import ycxx.diagnostics;
import ycxx.obj;
import ycxx.obj.archive;
import ycxx.link.elf.shared;

namespace ycxx::link::elf::hosted {
namespace {

using bytes = std::vector<std::uint8_t>;
using byte_view = std::span<const std::uint8_t>;

constexpr std::uint64_t executable_base = 0x400000;  // a shared object's addresses start at zero
constexpr std::uint64_t ehdr_size = 64, phdr_size = 56, shdr_size = 64, sym_size = 24, rela_size = 24, dyn_size = 16;
constexpr std::uint64_t got_entry = 8;
// A shared object's finalizer: seven AArch64 instructions (see `emit`).
constexpr std::uint64_t finalizer_size = 28;
constexpr std::uint16_t em_x86_64 = 62, em_aarch64 = 183;

// What differs between the machines outside the relocations themselves. AArch64 Linux kernels use
// 4, 16 or 64 KiB pages, so its segments start on 64 KiB boundaries (aaelf64's maximum page size).
struct machine {
  std::uint16_t number;
  std::uint64_t page_size, plt_entry;
  std::uint32_t copy, glob_dat, jump_slot, relative, absolute;  // the dynamic relocation types
  std::uint32_t code_fill;                                       // a word that pads .init and .fini without effect
  std::string_view name;
};
constexpr machine x86_64_machine{em_x86_64, 0x1000, 8, 5, 6, 7, 8, 1, 0x90909090, "x86-64"};
constexpr machine aarch64_machine{em_aarch64, 0x10000, 16, 1024, 1025, 1026, 1027, 257, 0xd503201f, "AArch64"};

constexpr std::uint32_t sht_progbits = 1, sht_symtab = 2, sht_strtab = 3, sht_rela = 4, sht_hash = 5,
                        sht_dynamic = 6, sht_nobits = 8, sht_rel = 9, sht_dynsym = 11, sht_init_array = 14,
                        sht_fini_array = 15, sht_preinit_array = 16, sht_group = 17, sht_symtab_shndx = 18,
                        sht_x86_64_unwind = 0x70000001, sht_gnu_verneed = 0x6ffffffe, sht_gnu_versym = 0x6fffffff;
constexpr std::uint64_t shf_write = 1, shf_alloc = 2, shf_execinstr = 4, shf_info_link = 0x40, shf_tls = 0x400,
                        shf_exclude = 0x80000000;
constexpr std::uint32_t shn_undef = 0, shn_loreserve = 0xff00, shn_abs = 0xfff1, shn_common = 0xfff2,
                        shn_xindex = 0xffff;
// A symbol's reserved section index (SHN_ABS, SHN_COMMON) is kept above every real index, so an
// SHN_XINDEX-extended index of 0xff00 or more is not mistaken for one.
constexpr std::uint32_t reserved = 0x80000000, sym_abs = reserved | shn_abs, sym_common = reserved | shn_common;
constexpr std::uint8_t stb_local = 0, stb_global = 1, stb_weak = 2, stb_gnu_unique = 10;
constexpr std::uint8_t stt_notype = 0, stt_object = 1, stt_func = 2, stt_section = 3, stt_file = 4,
                       stt_tls = 6, stt_gnu_ifunc = 10;
constexpr std::uint8_t stv_default = 0, stv_protected = 3;
constexpr std::uint32_t grp_comdat = 1;

constexpr std::uint32_t pt_load = 1, pt_dynamic = 2, pt_interp = 3, pt_phdr = 6, pt_tls = 7,
                        pt_gnu_eh_frame = 0x6474e550, pt_gnu_stack = 0x6474e551;
constexpr std::uint32_t pf_x = 1, pf_w = 2, pf_r = 4;

constexpr std::uint64_t dt_null = 0, dt_needed = 1, dt_pltrelsz = 2, dt_pltgot = 3, dt_hash = 4, dt_strtab = 5,
                        dt_symtab = 6, dt_rela = 7, dt_relasz = 8, dt_relaent = 9, dt_strsz = 10, dt_syment = 11,
                        dt_init = 12, dt_fini = 13, dt_soname = 14, dt_pltrel = 20, dt_debug = 21, dt_jmprel = 23, dt_flags = 30, dt_init_array = 25, dt_fini_array = 26, dt_init_arraysz = 27,
                        dt_fini_arraysz = 28, dt_preinit_array = 32, dt_preinit_arraysz = 33,
                        dt_versym = 0x6ffffff0, dt_flags_1 = 0x6ffffffb, dt_verneed = 0x6ffffffe,
                        dt_verneednum = 0x6fffffff;
constexpr std::uint64_t df_bind_now = 8, df_1_now = 1;

enum : std::uint32_t {
  r_none = 0, r_64 = 1, r_pc32 = 2, r_plt32 = 4, r_copy = 5, r_glob_dat = 6, r_gotpcrel = 9, r_32 = 10,
  r_32s = 11, r_dtpoff64 = 17, r_tlsgd = 19, r_tlsld = 20, r_dtpoff32 = 21, r_gottpoff = 22, r_tpoff32 = 23,
  r_pc64 = 24, r_gotoff64 = 25, r_gotpc32 = 26, r_size32 = 32, r_size64 = 33, r_gotpcrelx = 41,
  r_rex_gotpcrelx = 42,
};

template <std::unsigned_integral T>
T load(byte_view b, std::size_t offset) {
  T value = 0;
  for (std::size_t i = 0; i < sizeof(T); ++i) value |= static_cast<T>(T{b[offset + i]} << (8 * i));
  return value;
}

void store(std::span<std::uint8_t> out, std::size_t offset, std::size_t width, std::uint64_t value) {
  for (std::size_t i = 0; i < width; ++i) out[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

template <std::unsigned_integral T>
void append(bytes& out, T value) {
  const auto at = out.size();
  out.resize(at + sizeof(T));
  store(out, at, sizeof(T), value);
}

constexpr std::uint64_t align_up(std::uint64_t value, std::uint64_t align) {
  return align <= 1 ? value : (value + align - 1) & ~(align - 1);
}

std::string_view cstring(byte_view table, std::uint64_t offset) {
  if (offset >= table.size()) return {};
  const auto tail = table.subspan(offset);
  const auto end = std::ranges::find(tail, std::uint8_t{0});
  return {reinterpret_cast<const char*>(tail.data()), static_cast<std::size_t>(end - tail.begin())};
}

// ELF gABI "Hash Table" function, also the version-name hash of the LSB.
std::uint32_t elf_hash(std::string_view name) {
  std::uint32_t h = 0;
  for (unsigned char c : name) {
    h = (h << 4) + c;
    h ^= (h & 0xf0000000) >> 24;
    h &= 0x0fffffff;
  }
  return h;
}

// ---- Input objects -------------------------------------------------------------------------

struct rela {
  std::uint64_t offset;
  std::uint32_t type, symbol;
  std::int64_t addend;
};

struct section {
  std::string_view name;
  std::uint32_t type = 0;
  std::uint64_t flags = 0, align = 1, size = 0;
  byte_view data;  // file bytes; empty for SHT_NOBITS
  bytes edited;    // filtered .eh_frame contents, when `use_edited`
  bool use_edited = false;
  std::vector<rela> relas;
  bool live = false;
  bool eh_frame = false;
  int output = -1;
  std::uint64_t address = 0;

  byte_view contents() const { return use_edited ? byte_view(edited) : data; }
};

struct symbol {
  std::string_view name;
  std::uint8_t bind = 0, type = 0, visibility = 0;
  std::uint32_t shndx = 0;
  std::uint64_t value = 0, size = 0;
};

struct object {
  std::string name;
  std::uint16_t machine = em_x86_64;
  std::vector<section> sections;
  std::vector<symbol> symbols;
  std::uint32_t first_global = 0;
  std::vector<std::uint32_t> globals;  // symbol index - first_global -> global id
};

using comdat_signatures = std::set<std::string_view>;

std::expected<object, std::string> read_object(byte_view file, std::string name, comdat_signatures& signatures) {
  const auto fail = [&](std::string_view message) { return std::unexpected(std::format("{}: {}", name, message)); };
  if (file.size() < ehdr_size || file[0] != 0x7f || file[1] != 'E' || file[2] != 'L' || file[3] != 'F' ||
      file[4] != 2 || file[5] != 1 || load<std::uint16_t>(file, 16) != 1 ||
      (load<std::uint16_t>(file, 18) != em_x86_64 && load<std::uint16_t>(file, 18) != em_aarch64))
    return fail("expected a little-endian x86-64 or AArch64 ELF relocatable object");
  const auto shoff = load<std::uint64_t>(file, 40);
  std::uint64_t shnum = load<std::uint16_t>(file, 60);
  std::uint32_t shstrndx = load<std::uint16_t>(file, 62);
  if (load<std::uint16_t>(file, 58) != shdr_size || shoff > file.size() || file.size() - shoff < shdr_size)
    return fail("invalid ELF section header table");
  if (shnum == 0) shnum = load<std::uint64_t>(file, shoff + 32);
  if (shstrndx == shn_xindex) shstrndx = load<std::uint32_t>(file, shoff + 40);
  if (shnum == 0 || shnum > (file.size() - shoff) / shdr_size || shstrndx >= shnum)
    return fail("invalid ELF section header table");

  struct header {
    std::uint32_t name, type;
    std::uint64_t flags, offset, size;
    std::uint32_t link, info;
    std::uint64_t align, entsize;
  };
  std::vector<header> headers(shnum);
  for (std::size_t i = 0; i < shnum; ++i) {
    const auto h = file.subspan(shoff + i * shdr_size, shdr_size);
    headers[i] = {load<std::uint32_t>(h, 0), load<std::uint32_t>(h, 4), load<std::uint64_t>(h, 8),
                  load<std::uint64_t>(h, 24), load<std::uint64_t>(h, 32), load<std::uint32_t>(h, 40),
                  load<std::uint32_t>(h, 44), load<std::uint64_t>(h, 48), load<std::uint64_t>(h, 56)};
    if (headers[i].type != sht_nobits && headers[i].type != 0 &&
        (headers[i].offset > file.size() || headers[i].size > file.size() - headers[i].offset))
      return fail(std::format("ELF section {} is outside the file", i));
  }
  const auto section_bytes = [&](std::size_t i) {
    return headers[i].type == sht_nobits ? byte_view{} : file.subspan(headers[i].offset, headers[i].size);
  };
  const auto names = section_bytes(shstrndx);

  object o;
  o.name = std::move(name);
  o.machine = load<std::uint16_t>(file, 18);
  o.sections.resize(shnum);
  std::optional<std::size_t> symtab;
  std::optional<std::size_t> shndx_table;
  for (std::size_t i = 1; i < shnum; ++i) {
    const auto& h = headers[i];
    auto& s = o.sections[i];
    s.name = cstring(names, h.name);
    s.type = h.type;
    s.flags = h.flags;
    s.align = std::max<std::uint64_t>(h.align, 1);
    s.size = h.size;
    s.data = section_bytes(i);
    if (!std::has_single_bit(s.align)) return fail(std::format("invalid alignment of ELF section '{}'", s.name));
    if (h.type == sht_symtab) {
      if (symtab) return fail("multiple ELF symbol tables are unsupported");
      symtab = i;
    } else if (h.type == sht_symtab_shndx) {
      shndx_table = i;
    }
    const bool allocated = (h.flags & shf_alloc) != 0 && (h.flags & shf_exclude) == 0;
    const bool content = h.type == sht_progbits || h.type == sht_nobits || h.type == sht_init_array ||
                         h.type == sht_fini_array || h.type == sht_preinit_array ||
                         (h.type == sht_x86_64_unwind && o.machine == em_x86_64);
    s.live = allocated && content;
    if (allocated && !content && h.type != 7 /* SHT_NOTE */ && h.type != sht_group)
      return fail(std::format("unsupported allocated ELF section '{}' of type {:#x}", s.name, h.type));
    if (s.live && (s.name.starts_with(".note") || s.name == ".comment")) s.live = false;
    s.eh_frame = s.name == ".eh_frame";
  }
  if (!symtab) return o;  // an object without symbols contributes no relocatable references

  const auto& sh = headers[*symtab];
  if (sh.entsize != sym_size || sh.size % sym_size != 0 || sh.link >= shnum)
    return fail("invalid ELF symbol table");
  const auto strings = section_bytes(sh.link);
  const auto table = section_bytes(*symtab);
  const auto count = table.size() / sym_size;
  o.first_global = sh.info;
  if (o.first_global == 0 || o.first_global > count) return fail("invalid ELF symbol table first global index");
  const auto xindex = shndx_table ? section_bytes(*shndx_table) : byte_view{};
  o.symbols.resize(count);
  for (std::size_t i = 1; i < count; ++i) {
    const auto e = table.subspan(i * sym_size, sym_size);
    auto& s = o.symbols[i];
    s.name = cstring(strings, load<std::uint32_t>(e, 0));
    s.bind = e[4] >> 4;
    s.type = e[4] & 0xf;
    s.visibility = e[5] & 3;
    s.shndx = load<std::uint16_t>(e, 6);
    if (s.shndx == shn_xindex) {
      if (xindex.size() < 4 * (i + 1)) return fail("missing ELF extended section index");
      s.shndx = load<std::uint32_t>(xindex, 4 * i);
      if (s.shndx == shn_undef || s.shndx >= shnum) return fail(std::format("ELF symbol '{}' has an invalid section index", s.name));
    } else if (s.shndx >= shn_loreserve) {
      s.shndx |= reserved;
    }
    s.value = load<std::uint64_t>(e, 8);
    s.size = load<std::uint64_t>(e, 16);
    if (s.shndx != shn_undef && s.shndx < reserved && s.shndx >= shnum)
      return fail(std::format("ELF symbol '{}' has an invalid section index", s.name));
    if ((i < o.first_global) != (s.bind == stb_local))
      return fail(std::format("ELF symbol '{}' is out of local/global order", s.name));
  }

  // The first group with a signature wins; later copies are discarded (gABI "Section Groups").
  for (std::size_t i = 1; i < shnum; ++i) {
    if (headers[i].type != sht_group) continue;
    const auto words = section_bytes(i);
    if (words.size() < 4 || words.size() % 4 != 0 || headers[i].info >= count)
      return fail("invalid ELF section group");
    if ((load<std::uint32_t>(words, 0) & grp_comdat) == 0) continue;
    if (signatures.insert(o.symbols[headers[i].info].name).second) continue;
    for (std::size_t w = 4; w < words.size(); w += 4) {
      const auto member = load<std::uint32_t>(words, w);
      if (member == 0 || member >= shnum) return fail("invalid ELF section group member");
      o.sections[member].live = false;
    }
  }

  for (std::size_t i = 1; i < shnum; ++i) {
    const auto& h = headers[i];
    if (h.type != sht_rela && h.type != sht_rel) continue;
    if (h.info == 0 || h.info >= shnum) {
      if ((h.flags & shf_info_link) != 0) return fail("invalid ELF relocation section target");
      continue;
    }
    auto& target = o.sections[h.info];
    if (!target.live) continue;
    if (h.type == sht_rel) return fail(std::format("SHT_REL relocations for '{}' are unsupported", target.name));
    if (h.link != *symtab || h.entsize != rela_size || h.size % rela_size != 0)
      return fail(std::format("invalid ELF relocation section for '{}'", target.name));
    const auto entries = section_bytes(i);
    for (std::size_t at = 0; at < entries.size(); at += rela_size) {
      const auto info = load<std::uint64_t>(entries, at + 8);
      rela r{load<std::uint64_t>(entries, at), static_cast<std::uint32_t>(info), static_cast<std::uint32_t>(info >> 32),
             static_cast<std::int64_t>(load<std::uint64_t>(entries, at + 16))};
      if (r.symbol >= count) return fail(std::format("invalid ELF relocation symbol in '{}'", target.name));
      if (r.offset > target.size) return fail(std::format("ELF relocation outside '{}'", target.name));
      target.relas.push_back(r);
    }
    std::ranges::stable_sort(target.relas, {}, &rela::offset);
  }
  return o;
}

// ---- Global symbols ------------------------------------------------------------------------

enum class state : std::uint8_t { undefined, lazy, defined, common, shared, synthetic };

struct global {
  std::string_view name;
  state st = state::undefined;
  bool weak_definition = false;
  bool strong_reference = false;
  bool referenced = false;
  std::uint8_t visibility = stv_default;
  std::uint32_t object = 0, symbol = 0;  // defined or common
  std::uint32_t library = 0;             // shared
  const shared_symbol* shared = nullptr;
  std::uint32_t archive = 0;  // lazy
  std::size_t member = 0;
  std::uint64_t common_size = 0, common_align = 1;
  // Output state.
  std::uint64_t address = 0;
  std::int32_t got = -1, tpoff_got = -1, plt = -1, dynsym = -1;
  bool copy = false, dynamic_abs = false, exported = false;
  bool shadows_shared = false;  // a shared input also exports this name, which the executable defines
  bool imported_by_shared = false;  // a shared input references this name
  bool needed_by_shared = false;    // ... and not weakly, so it fetches archive members as a reference would
  std::uint32_t importer = 0;       // the first shared input that needs it
  std::string_view first_reference;
};

struct archive_state {
  std::string name;
  obj::archive::contents contents;
  std::vector<std::uint8_t> fetched;
};

struct library_state {
  shared_object library;
  bool as_needed = false;
  bool used = false;
};

// The linker-defined symbols an executable may reference.
constexpr std::array synthetic_names{
    std::string_view{"_GLOBAL_OFFSET_TABLE_"}, std::string_view{"__dso_handle"}, std::string_view{"_DYNAMIC"},
    std::string_view{"__init_array_start"}, std::string_view{"__init_array_end"},
    std::string_view{"__fini_array_start"}, std::string_view{"__fini_array_end"},
    std::string_view{"__preinit_array_start"}, std::string_view{"__preinit_array_end"},
    std::string_view{"__ehdr_start"}, std::string_view{"__executable_start"}, std::string_view{"_etext"},
    std::string_view{"etext"}, std::string_view{"__etext"}, std::string_view{"_edata"}, std::string_view{"edata"},
    std::string_view{"__bss_start"}, std::string_view{"_end"}, std::string_view{"end"},
    std::string_view{"__GNU_EH_FRAME_HDR"},
};

// ---- Output sections ------------------------------------------------------------------------

enum out : std::uint8_t {
  o_interp, o_hash, o_dynsym, o_dynstr, o_versym, o_verneed, o_rela_dyn, o_rela_plt, o_rodata, o_gcc_except,
  o_eh_frame_hdr,
  o_eh_frame,                       // R
  o_init, o_plt, o_text, o_fini,    // RX
  o_tdata, o_tbss, o_preinit_array, o_init_array, o_fini_array, o_data_rel_ro, o_dynamic, o_got, o_data,
  o_bss,                            // RW
  o_count
};
constexpr out first_rx = o_init, first_rw = o_tdata;

struct output {
  std::string_view name;
  std::uint32_t type;
  std::uint64_t flags;
  std::uint64_t align = 1, size = 0, address = 0, entsize = 0;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> inputs;  // object, section
};

output make_output(std::string_view name, std::uint32_t type, std::uint64_t flags, std::uint64_t align = 1,
                   std::uint64_t entsize = 0) {
  output o{name, type, flags, align, 0, 0, entsize, {}};
  return o;
}

std::array<output, o_count> make_outputs() {
  constexpr auto a = shf_alloc, aw = shf_alloc | shf_write, ax = shf_alloc | shf_execinstr;
  return {{
      make_output(".interp", sht_progbits, a), make_output(".hash", sht_hash, a, 8, 4),
      make_output(".dynsym", sht_dynsym, a, 8, sym_size), make_output(".dynstr", sht_strtab, a),
      make_output(".gnu.version", sht_gnu_versym, a, 2, 2), make_output(".gnu.version_r", sht_gnu_verneed, a, 8),
      make_output(".rela.dyn", sht_rela, a, 8, rela_size), make_output(".rela.plt", sht_rela, a, 8, rela_size),
      make_output(".rodata", sht_progbits, a),
      make_output(".gcc_except_table", sht_progbits, a), make_output(".eh_frame_hdr", sht_progbits, a, 4),
      make_output(".eh_frame", sht_progbits, a, 8),
      make_output(".init", sht_progbits, ax), make_output(".plt", sht_progbits, ax, 16),
      make_output(".text", sht_progbits, ax), make_output(".fini", sht_progbits, ax),
      make_output(".tdata", sht_progbits, aw | shf_tls), make_output(".tbss", sht_nobits, aw | shf_tls),
      make_output(".preinit_array", sht_preinit_array, aw, 8, 8), make_output(".init_array", sht_init_array, aw, 8, 8),
      make_output(".fini_array", sht_fini_array, aw, 8, 8), make_output(".data.rel.ro", sht_progbits, aw),
      make_output(".dynamic", sht_dynamic, aw, 8, dyn_size), make_output(".got", sht_progbits, aw, 8, 8),
      make_output(".data", sht_progbits, aw), make_output(".bss", sht_nobits, aw),
  }};
}

std::optional<out> output_for(const section& s) {
  const auto prefixed = [&](std::string_view prefix) {
    return s.name == prefix || (s.name.starts_with(prefix) && s.name[prefix.size()] == '.');
  };
  if ((s.flags & shf_tls) != 0) return s.type == sht_nobits ? o_tbss : o_tdata;
  if (s.type == sht_init_array || prefixed(".init_array")) return o_init_array;
  if (s.type == sht_fini_array || prefixed(".fini_array")) return o_fini_array;
  if (s.type == sht_preinit_array || prefixed(".preinit_array")) return o_preinit_array;
  if (prefixed(".ctors") || prefixed(".dtors")) return std::nullopt;
  if (s.name == ".init") return o_init;
  if (s.name == ".fini") return o_fini;
  if (s.eh_frame) return o_eh_frame;
  if ((s.flags & shf_execinstr) != 0) return o_text;
  if (s.type == sht_nobits) return o_bss;
  if ((s.flags & shf_write) != 0) return prefixed(".data.rel.ro") ? o_data_rel_ro : o_data;
  if (prefixed(".gcc_except_table")) return o_gcc_except;
  return o_rodata;
}

// `.init_array.N` runs by ascending priority N, before the unnumbered contributions.
std::uint64_t init_priority(std::string_view name) {
  for (std::string_view prefix : {".init_array.", ".fini_array.", ".preinit_array."}) {
    if (!name.starts_with(prefix)) continue;
    std::uint64_t value = 0;
    const auto digits = name.substr(prefix.size());
    if (std::from_chars(digits.data(), digits.data() + digits.size(), value).ec == std::errc{}) return value;
  }
  return std::numeric_limits<std::uint64_t>::max();
}

// ---- Exception frames --------------------------------------------------------------------

std::optional<std::uint64_t> uleb(byte_view b, std::size_t& at) {
  std::uint64_t value = 0;
  for (unsigned shift = 0; at < b.size() && shift < 64; shift += 7) {
    const auto byte = b[at++];
    value |= std::uint64_t{byte & 0x7fu} << shift;
    if ((byte & 0x80) == 0) return value;
  }
  return std::nullopt;
}

// The FDE address encoding of a CIE's 'R' augmentation (DWARF 4 §7.23 and the LSB
// "Exception Frames"); nullopt for a form this linker cannot decode for the search table.
std::optional<std::uint8_t> fde_encoding(byte_view cie) {
  // length(4) id(4) version(1) augmentation...
  if (cie.size() < 10) return std::nullopt;
  const auto version = cie[8];
  std::size_t at = 9;
  const auto augmentation = cstring(cie, at);
  at += augmentation.size() + 1;
  if (version >= 4) at += 2;  // address size and segment selector size
  if (!uleb(cie, at)) return std::nullopt;  // code alignment
  if (!uleb(cie, at)) return std::nullopt;  // data alignment (SLEB128 has the same length rules)
  if (version == 1) ++at;
  else if (!uleb(cie, at)) return std::nullopt;
  if (augmentation.empty() || augmentation[0] != 'z') return std::uint8_t{0};  // DW_EH_PE_absptr
  if (!uleb(cie, at)) return std::nullopt;
  for (const char c : augmentation.substr(1)) {
    if (at >= cie.size()) return std::nullopt;
    switch (c) {
      case 'R': return cie[at];
      case 'L': ++at; break;
      case 'P': {
        const auto encoding = cie[at++];
        static constexpr std::array<std::uint8_t, 5> widths{8, 0, 2, 4, 8};
        const auto form = encoding & 0x0f;
        const std::size_t width = form == 0 ? 8 : (form & 7) < widths.size() ? widths[form & 7] : 0;
        if (width == 0) return std::nullopt;
        at += width;
        break;
      }
      case 'S':
      case 'B': break;
      default: return std::nullopt;
    }
  }
  return std::uint8_t{0};
}

// Remove the FDEs of discarded functions. A kept FDE's CIE pointer is relative to itself and
// is rewritten after removal. Each FDE's initial location is its first relocation.
std::expected<void, std::string> filter_eh_frame(object& o, section& s,
                                                 const std::function<bool(const object&, std::uint32_t)>& dead) {
  const auto in = s.data;
  bytes kept;
  std::vector<rela> relas;
  std::map<std::uint64_t, std::uint64_t> cie_moves;
  std::size_t next = 0;
  for (std::size_t at = 0; at + 4 <= in.size();) {
    const std::uint64_t length = load<std::uint32_t>(in, at);
    if (length == 0) break;  // terminator
    if (length == 0xffffffff) return std::unexpected(std::format("{}: 64-bit .eh_frame records are unsupported", o.name));
    const auto size = 4 + length;
    if (size > in.size() - at || length < 4)
      return std::unexpected(std::format("{}: truncated .eh_frame record", o.name));
    const auto id = load<std::uint32_t>(in, at + 4);
    while (next < s.relas.size() && s.relas[next].offset < at) ++next;
    auto first = next;
    auto last = first;
    while (last < s.relas.size() && s.relas[last].offset < at + size) ++last;
    bool keep = true;
    if (id != 0) {
      keep = first < last && s.relas[first].offset == at + 8 && !dead(o, s.relas[first].symbol);
      const auto cie = at + 4 - id;
      if (keep && !cie_moves.contains(cie))
        return std::unexpected(std::format("{}: .eh_frame FDE refers to an unknown CIE", o.name));
      if (keep) {
        const auto moved = kept.size();
        kept.insert(kept.end(), in.begin() + at, in.begin() + at + size);
        store(kept, moved + 4, 4, moved + 4 - cie_moves.at(cie));
        for (auto i = first; i < last; ++i) relas.push_back({s.relas[i].offset - at + moved, s.relas[i].type,
                                                             s.relas[i].symbol, s.relas[i].addend});
      }
    } else {
      cie_moves[at] = kept.size();
      const auto moved = kept.size();
      kept.insert(kept.end(), in.begin() + at, in.begin() + at + size);
      for (auto i = first; i < last; ++i)
        relas.push_back({s.relas[i].offset - at + moved, s.relas[i].type, s.relas[i].symbol, s.relas[i].addend});
    }
    next = last;
    at += size;
  }
  s.edited = std::move(kept);
  s.use_edited = true;
  s.size = s.edited.size();
  s.relas = std::move(relas);
  return {};
}

// ---- The link ------------------------------------------------------------------------------

struct got_key {
  std::uint32_t kind;  // 0: global address, 1: local address, 2: global TP offset, 3: local TP offset
  std::uint32_t object, symbol;
  auto operator<=>(const got_key&) const = default;
};

struct got_slot {
  got_key key;
  std::uint64_t value = 0;      // link-time contents
  std::int32_t dynsym = -1;     // GLOB_DAT import
  bool address = true;          // an address the code loads; false for a PLT entry's slot alone
  std::size_t reloc = 0;        // its dynamic relocation's index, when it has one
};

struct dyn_reloc {
  std::uint64_t address;
  std::uint32_t type, dynsym;
  std::int64_t addend;
};

class linker {
 public:
  linker(std::span<const input> inputs, const options& opts)
      : inputs_(inputs), opts_(opts), shared_(opts.soname.has_value()), base_(shared_ ? 0 : executable_base) {}

  std::expected<bytes, std::string> run();

 private:
  std::span<const input> inputs_;
  const options& opts_;
  const bool shared_;         // an AArch64 shared object, not an executable
  const std::uint64_t base_;  // the address of the image's first byte
  comdat_signatures signatures_;
  std::deque<object> objects_;
  std::vector<archive_state> archives_;
  std::deque<library_state> libraries_;  // exports are referenced by address
  std::vector<global> globals_;
  std::unordered_map<std::string_view, std::uint32_t> names_;
  std::deque<std::pair<std::uint32_t, std::size_t>> fetches_;
  std::array<output, o_count> outs_ = make_outputs();
  std::vector<got_slot> got_;
  std::map<got_key, std::uint32_t> got_index_;
  std::vector<std::uint32_t> plt_;          // global ids
  std::vector<std::uint32_t> dynsyms_;      // global ids, after the null symbol
  std::vector<dyn_reloc> dyn_relocs_;
  std::vector<dyn_reloc> plt_relocs_;       // JUMP_SLOT, in .rela.plt (shared output)
  std::size_t relative_count_ = 0;          // RELATIVE relocations of data addresses (shared output)
  std::vector<std::pair<std::uint64_t, std::uint64_t>> relatives_;  // their addresses and values
  std::vector<std::uint32_t> copies_;       // global ids with copy relocations
  std::vector<std::pair<std::uint32_t, std::uint32_t>> copy_aliases_;  // alias, copy: one object, two names
  std::vector<std::uint32_t> commons_;      // global ids of common symbols
  std::uint64_t dso_handle_ = 0;            // offset in the synthetic .bss tail
  std::uint64_t bss_tail_ = 0, bss_tail_align_ = 8, bss_tail_offset_ = 0;
  std::uint64_t tls_start_ = 0, tls_size_ = 0, tls_align_ = 1;
  bool needs_dso_handle_ = false;
  // A shared object whose code registers destructors with __cxa_atexit, which a C++ runtime's
  // startup file would finalize, gets a .fini_array entry that calls __cxa_finalize(&__dso_handle).
  bool finalizer_ = false;
  std::uint32_t cxa_finalize_ = 0;  // its global id
  std::uint64_t finalizer_address_ = 0;
  const machine* m_ = nullptr;  // the first input's; every other input must match it

  std::uint32_t intern(std::string_view name) {
    const auto [it, inserted] = names_.try_emplace(name, static_cast<std::uint32_t>(globals_.size()));
    if (inserted) {
      globals_.emplace_back();
      globals_.back().name = name;
    }
    return it->second;
  }

  std::expected<void, std::string> add_object(object o);
  std::expected<void, std::string> add_archive(const input& in);
  std::expected<void, std::string> add_shared(const input& in);
  std::expected<void, std::string> add_manifest(const abi_manifest& manifest, abi_version target_ver);
  std::expected<void, std::string> drain();
  std::expected<void, std::string> resolve();
  std::expected<void, std::string> scan();
  std::expected<void, std::string> need_got(const got_key& key, const global* g, bool address = true);
  std::uint32_t need_dynsym(std::uint32_t id);
  std::expected<void, std::string> same_machine(std::uint16_t number, std::string_view name);
  // The AArch64 counterparts of the x86-64 relocation cases in `scan` and `emit` (aaelf64 §5.7).
  std::expected<void, std::string> scan_aarch64(std::uint32_t oi, const section& s, const rela& r);
  std::expected<void, std::string> scan_aarch64_shared(std::uint32_t oi, const section& s, const rela& r);
  std::expected<void, std::string> apply_aarch64(bytes& image, std::uint32_t oi, const section& s, const rela& r,
                                                 std::uint64_t S, std::uint64_t got_address);
  std::expected<bytes, std::string> emit();

  // A name another module's definition can replace (ELF gABI, "Symbol Table"): in a shared object,
  // a default-visible definition, or an undefined name, which the loader binds.
  bool preemptible(const global& g) const {
    return shared_ && g.visibility == stv_default &&
           (g.st == state::defined || g.st == state::common || g.st == state::undefined);
  }
  // Whether a GOT access of a symbol (null for a local one) takes the symbol's own address
  // instead, as ADRP and ADD (#2022): it resolves in this image and nothing can replace it. An
  // undefined weak name keeps its slot, which holds zero: a PC-relative address cannot be zero.
  bool got_relaxed(const global* g) const {
    if (!g) return true;
    if (g->st == state::undefined) return false;
    if (shared_) return !preemptible(*g);
    return g->st == state::defined || g->st == state::common || g->st == state::synthetic;
  }
  // A shared object's undefined weak name that no other module can define (hidden): its
  // address is zero, with no dynamic symbol or relocation.
  bool absent(const global* g) const { return g && g->st == state::undefined && !preemptible(*g); }
  // Whether a shared object's ABS64 relocation of a symbol (null for a local one) becomes a
  // RELATIVE one: the address is in this image, which the loader may place anywhere.
  bool relative_abs64(const global* g) const { return shared_ && (!g || (!preemptible(*g) && g->st != state::undefined)); }

  bool symbol_dead(const object& o, std::uint32_t index) const {
    if (index >= o.first_global) return false;
    const auto& s = o.symbols[index];
    return s.shndx != shn_undef && s.shndx < reserved && !o.sections[s.shndx].live;
  }
  // The thread pointer's offset of a TLS address: below the thread pointer on x86-64 (psABI
  // variant II), above its 16-byte control block on AArch64 (variant I).
  std::uint64_t tpoff(std::uint64_t address) const {
    if (m_ == &aarch64_machine) return address - tls_start_ + align_up(16, tls_align_);
    return address - tls_start_ - align_up(tls_size_, tls_align_);
  }
};

std::expected<void, std::string> linker::same_machine(std::uint16_t number, std::string_view name) {
  const machine* m = number == em_aarch64 ? &aarch64_machine : number == em_x86_64 ? &x86_64_machine : nullptr;
  if (!m) return std::unexpected(std::format("{}: unsupported ELF machine {}", name, number));
  if (!m_) m_ = m;
  if (m != m_) return std::unexpected(std::format("{}: an {} input in an {} link", name, m->name, m_->name));
  return {};
}

std::expected<void, std::string> linker::add_object(object o) {
  if (auto same = same_machine(o.machine, o.name); !same) return same;
  const auto index = static_cast<std::uint32_t>(objects_.size());
  auto& obj = objects_.emplace_back(std::move(o));
  obj.globals.resize(obj.symbols.size() - std::min<std::size_t>(obj.symbols.size(), obj.first_global));
  for (std::size_t i = obj.first_global; i < obj.symbols.size(); ++i) {
    const auto& s = obj.symbols[i];
    if (s.bind != stb_global && s.bind != stb_weak && s.bind != stb_gnu_unique)
      return std::unexpected(std::format("{}: unsupported binding of ELF symbol '{}'", obj.name, s.name));
    const auto id = intern(s.name);
    obj.globals[i - obj.first_global] = id;
    auto& g = globals_[id];
    if (s.visibility != stv_default && (g.visibility == stv_default || g.visibility == stv_protected))
      g.visibility = s.visibility;
    const bool in_dead_section = s.shndx != shn_undef && s.shndx < reserved && !obj.sections[s.shndx].live;
    if (in_dead_section) continue;  // a discarded group's copy: the kept group defines the name
    if (s.shndx == shn_undef) {
      g.referenced = true;
      if (g.first_reference.empty()) g.first_reference = obj.name;
      if (s.bind == stb_weak) continue;
      g.strong_reference = true;
      if (g.st == state::lazy) {
        const auto& archive = archives_[g.archive];
        if (!archive.fetched[g.member]) fetches_.emplace_back(g.archive, g.member);
      }
      continue;
    }
    if (s.type == stt_gnu_ifunc)
      return std::unexpected(std::format("{}: ELF IFUNC definition '{}' is unsupported", obj.name, s.name));
    if (s.shndx == sym_common) {
      if (g.st == state::defined) continue;
      if (g.st != state::common) {
        if (g.st == state::shared) g.shadows_shared = true;
        g.st = state::common;
        g.object = index;
        g.symbol = static_cast<std::uint32_t>(i);
      }
      g.common_size = std::max(g.common_size, s.size);
      g.common_align = std::max<std::uint64_t>(g.common_align, std::max<std::uint64_t>(s.value, 1));
      continue;
    }
    const bool weak = s.bind == stb_weak;
    if (g.st == state::defined) {
      if (!g.weak_definition && !weak)
        return std::unexpected(std::format("duplicate symbol {} in {} and {}",
            diagnostics::linker_symbol_text(s.name, diagnostics::CxxSymbolFormat::elf), objects_[g.object].name, obj.name));
      if (!(g.weak_definition && !weak)) continue;
    }
    if (g.st == state::shared) g.shadows_shared = true;
    g.st = state::defined;
    g.object = index;
    g.symbol = static_cast<std::uint32_t>(i);
    g.weak_definition = weak;
  }
  return {};
}

std::expected<void, std::string> linker::drain() {
  while (!fetches_.empty()) {
    const auto [a, m] = fetches_.front();
    fetches_.pop_front();
    auto& archive = archives_[a];
    if (archive.fetched[m]) continue;
    archive.fetched[m] = 1;
    const auto& member = archive.contents.members[m];
    const auto data = std::span(reinterpret_cast<const std::uint8_t*>(member.data.data()), member.data.size());
    auto o = read_object(data, std::format("{}({})", archive.name, member.name), signatures_);
    if (!o) return std::unexpected(o.error());
    if (auto added = add_object(std::move(*o)); !added) return added;
  }
  return {};
}

std::expected<void, std::string> linker::add_archive(const input& in) {
  auto contents = obj::archive::read(in.file.bytes(), in.file.name);
  if (!contents) return std::unexpected(contents.error());
  const auto index = static_cast<std::uint32_t>(archives_.size());
  archives_.push_back({in.file.name, std::move(*contents), {}});
  auto& archive = archives_.back();
  archive.fetched.resize(archive.contents.members.size());
  for (const auto& [name, member] : archive.contents.symbols) {
    const auto found = names_.find(name);
    if (found == names_.end()) {
      auto& g = globals_[intern(name)];
      g.st = state::lazy;
      g.archive = index;
      g.member = member;
      continue;
    }
    auto& g = globals_[found->second];
    if (g.st != state::undefined) continue;
    if (g.strong_reference || g.needed_by_shared) {
      fetches_.emplace_back(index, member);
      if (auto done = drain(); !done) return done;
    } else {
      g.st = state::lazy;
      g.archive = index;
      g.member = member;
    }
  }
  return drain();
}

std::expected<void, std::string> linker::add_shared(const input& in) {
  const auto data = std::span(reinterpret_cast<const std::uint8_t*>(in.file.bytes().data()), in.file.bytes().size());
  auto library = read_shared_object(data, in.file.name, true);
  if (!library) return std::unexpected(library.error());
  if (auto same = same_machine(library->machine, in.file.name); !same) return same;
  const auto index = static_cast<std::uint32_t>(libraries_.size());
  libraries_.push_back({std::move(*library), in.as_needed, false});
  for (const auto& e : libraries_.back().library.exports) {
    auto& g = globals_[intern(e.name)];
    if (g.st == state::defined || g.st == state::common) g.shadows_shared = true;
    // An archive member nothing has fetched has not defined a weakly referenced name.
    const bool unfetched_weak = g.st == state::lazy && g.referenced && !g.strong_reference;
    if (g.st != state::undefined && !unfetched_weak) continue;
    g.st = state::shared;
    g.library = index;
    g.shared = &e;
  }
  // The library's undefined names are references too: an archive member that defines one is
  // fetched, and the executable exports the definition, as when a library calls back into the
  // program or needs a runtime routine the program links statically.
  const auto& added = libraries_.back().library;
  for (const auto& name : added.imports) globals_[intern(name)].imported_by_shared = true;
  for (const auto& name : added.strong_imports) {
    auto& g = globals_[intern(name)];
    if (!g.needed_by_shared) g.importer = index;
    g.needed_by_shared = true;
    if (g.st == state::lazy && !archives_[g.archive].fetched[g.member]) fetches_.emplace_back(g.archive, g.member);
  }
  return drain();
}

std::expected<void, std::string> linker::add_manifest(const abi_manifest& manifest, abi_version target_ver) {
  if (manifest.elf_machine != 0) {
    if (auto same = same_machine(manifest.elf_machine, manifest.target_name); !same) return same;
  }
  std::vector<std::string> sonames;
  for (const abi_symbol& sym : manifest.symbols) {
    if (!sym.available_in(target_ver)) continue;
    if (!std::ranges::contains(sonames, sym.soname)) sonames.emplace_back(sym.soname);
  }
  for (const std::string& soname : sonames) {
    shared_object lib;
    lib.name = std::format("<abi-manifest:{}:{}>", manifest.target_name, soname);
    lib.soname = soname;
    lib.machine = manifest.elf_machine != 0 ? manifest.elf_machine : em_x86_64;
    for (const abi_symbol& sym : manifest.symbols) {
      if (sym.soname != soname || !sym.available_in(target_ver)) continue;
      shared_symbol ex;
      ex.name = std::string(sym.name);
      ex.supported_function = sym.kind == abi_symbol_kind::function;
      ex.type = sym.kind == abi_symbol_kind::function ? stt_func : stt_object;
      ex.size = sym.size;
      ex.version = std::string(sym.version_name);
      lib.exports.push_back(std::move(ex));
    }
    std::ranges::sort(lib.exports, {}, &shared_symbol::name);
    const auto index = static_cast<std::uint32_t>(libraries_.size());
    libraries_.push_back({std::move(lib), /*as_needed=*/true, false});
    for (const auto& e : libraries_.back().library.exports) {
      auto& g = globals_[intern(e.name)];
      if (g.st == state::defined || g.st == state::common) g.shadows_shared = true;
      const bool unfetched_weak = g.st == state::lazy && g.referenced && !g.strong_reference;
      if (g.st != state::undefined && !unfetched_weak) continue;
      g.st = state::shared;
      g.library = index;
      g.shared = &e;
    }
  }
  return drain();
}

// The undefined names of a link, sorted, at most 20 of them.
std::string undefined_message(std::vector<std::string>& missing) {
  std::ranges::sort(missing);
  std::string message;
  for (const auto& m : missing | std::views::take(20)) message += (message.empty() ? "" : "\n") + m;
  if (missing.size() > 20) message += std::format("\n... and {} more undefined symbols", missing.size() - 20);
  return message;
}

std::expected<void, std::string> linker::resolve() {
  for (const auto& name : opts_.undefined) {
    auto& g = globals_[intern(name)];
    g.referenced = g.strong_reference = true;
    if (g.first_reference.empty()) g.first_reference = "the command line";
  }
  for (const auto& in : inputs_) {
    std::expected<void, std::string> added;
    switch (in.kind) {
      case input_kind::object: {
        const auto data = std::span(reinterpret_cast<const std::uint8_t*>(in.file.bytes().data()), in.file.bytes().size());
        auto o = read_object(data, in.file.name, signatures_);
        if (!o) return std::unexpected(o.error());
        added = add_object(std::move(*o));
        if (added) added = drain();
        break;
      }
      case input_kind::archive: added = add_archive(in); break;
      case input_kind::shared: added = add_shared(in); break;
    }
    if (!added) return added;
  }
  const abi_manifest* manifest = abi_manifest_for(opts_.manifest);
  if (manifest) {
    if (auto added = add_manifest(*manifest, opts_.target_version); !added) return added;
  }

  std::vector<std::string> missing;
  for (auto& g : globals_) {
    if (g.st == state::lazy && g.strong_reference) return std::unexpected(std::format("unresolved archive symbol '{}'", g.name));
    if (g.st != state::undefined && g.st != state::lazy) continue;
    if (!g.referenced) continue;
    if (std::ranges::contains(synthetic_names, g.name)) {
      g.st = state::synthetic;
      if (g.name == "__dso_handle") needs_dso_handle_ = true;
      continue;
    }
    // A weak reference with no definition is zero. A shared object leaves a default-visible name
    // to the loader, which binds it in the process's other modules.
    if (!g.strong_reference || (shared_ && g.visibility == stv_default)) {
      g.st = state::undefined;
    } else if (manifest) {
      auto check = manifest->lookup(g.name, opts_.target_version);
      if (!check && check.error().status == abi_lookup_status::requires_newer_version && check.error().symbol) {
        missing.push_back(std::format("symbol {} requires {} {}, but target specifies {} {} (referenced from {})",
            diagnostics::linker_symbol_text(g.name, diagnostics::CxxSymbolFormat::elf),
            manifest->platform_label, check.error().symbol->introduced.format(),
            manifest->platform_label, opts_.target_version.format(), g.first_reference));
      } else {
        missing.push_back(std::format("undefined {}symbol {} (referenced from {})", shared_ ? "hidden " : "",
            diagnostics::linker_symbol_text(g.name, diagnostics::CxxSymbolFormat::elf), g.first_reference));
      }
    } else {
      missing.push_back(std::format("undefined {}symbol {} (referenced from {})", shared_ ? "hidden " : "",
          diagnostics::linker_symbol_text(g.name, diagnostics::CxxSymbolFormat::elf), g.first_reference));
    }
  }
  if (!missing.empty()) return std::unexpected(undefined_message(missing));
  for (auto& g : globals_) {
    if (g.st == state::lazy) g.st = state::undefined;
    if (g.st == state::shared && g.referenced) libraries_[g.library].used = true;
    if (g.st == state::common) commons_.push_back(static_cast<std::uint32_t>(&g - globals_.data()));
  }
  // A library's own undefined names must be defined somewhere the loader looks: by the
  // executable, which exports a visible definition, or by another library. Only a library whose
  // dependencies are all inputs can be checked; the others may find a name in a dependency.
  const auto checked = [&](std::uint32_t li) {
    return std::ranges::all_of(libraries_[li].library.needed, [&](const std::string& soname) {
      return std::ranges::contains(libraries_, soname, [](const library_state& l) { return l.library.soname; });
    });
  };
  for (const auto& g : globals_) {
    if (!g.needed_by_shared || !checked(g.importer)) continue;
    const auto& library = libraries_[g.importer].library.name;
    if ((g.st == state::defined || g.st == state::common) && g.visibility != stv_default && g.visibility != stv_protected)
      missing.push_back(std::format("hidden symbol '{}' in {} is referenced by shared object {}", g.name,
                                    objects_[g.object].name, library));
    else if (g.st == state::undefined)
      missing.push_back(std::format("undefined symbol {} (referenced from {})",
          diagnostics::linker_symbol_text(g.name, diagnostics::CxxSymbolFormat::elf), library));
  }
  if (!missing.empty()) return std::unexpected(undefined_message(missing));
  // The loader binds a library's references to the executable's definition of the same name
  // only if the executable exports it, as when a program supplies its own malloc or a library
  // calls back into it. A shared object exports every default-visible or protected definition.
  for (auto& g : globals_) {
    if ((g.st == state::defined || g.st == state::common) && (shared_ || g.shadows_shared || g.imported_by_shared) &&
        (g.visibility == stv_default || g.visibility == stv_protected))
      g.exported = true;
  }
  for (const auto& name : opts_.export_dynamic) {
    const auto found = names_.find(name);
    if (found != names_.end() && globals_[found->second].st == state::defined) globals_[found->second].exported = true;
  }
  // Destructors registered with __cxa_atexit under this object's __dso_handle must run when the
  // loader unloads it (Itanium C++ ABI §3.3.5), before its code is unmapped. The call is weak: a
  // process with no C++ runtime registered none.
  if (shared_ && needs_dso_handle_) {
    const auto id = intern("__cxa_finalize");
    auto& g = globals_[id];
    if (g.st == state::undefined && g.visibility == stv_default) {
      g.referenced = true;
      finalizer_ = true;
      cxa_finalize_ = id;
    }
  }
  return {};
}

std::uint32_t linker::need_dynsym(std::uint32_t id) {
  auto& g = globals_[id];
  if (g.dynsym < 0) {
    g.dynsym = static_cast<std::int32_t>(dynsyms_.size() + 1);
    dynsyms_.push_back(id);
  }
  return static_cast<std::uint32_t>(g.dynsym);
}

std::expected<void, std::string> linker::need_got(const got_key& key, const global* g, bool address) {
  if (const auto found = got_index_.find(key); found != got_index_.end()) {
    got_[found->second].address |= address;
    return {};
  }
  got_index_.emplace(key, static_cast<std::uint32_t>(got_.size()));
  got_slot slot{key, 0, -1, address};
  if (g && (g->st == state::shared || preemptible(*g)) && key.kind == 0)
    slot.dynsym = static_cast<std::int32_t>(need_dynsym(key.object));
  if (g && g->st == state::shared && key.kind == 2)
    return std::unexpected(std::format("initial-exec TLS imports such as '{}' are unsupported", g->name));
  got_.push_back(slot);
  return {};
}

std::expected<void, std::string> linker::scan() {
  for (std::uint32_t oi = 0; oi < objects_.size(); ++oi) {
    auto& o = objects_[oi];
    for (auto& s : o.sections) {
      if (!s.live || !s.eh_frame) continue;
      auto filtered = filter_eh_frame(o, s, [this](const object& obj, std::uint32_t sym) { return symbol_dead(obj, sym); });
      if (!filtered) return filtered;
    }
  }
  for (std::uint32_t oi = 0; oi < objects_.size(); ++oi) {
    auto& o = objects_[oi];
    for (std::uint32_t si = 0; si < o.sections.size(); ++si) {
      auto& s = o.sections[si];
      if (!s.live) continue;
      const auto target = output_for(s);
      if (!target) return std::unexpected(std::format("{}: unsupported ELF section '{}'", o.name, s.name));
      if (shared_ && (*target == o_tdata || *target == o_tbss))
        return std::unexpected(std::format("{}: thread-local storage ('{}') is unsupported in ELF shared output", o.name,
                                           s.name));
      // The loader runs only the executable's preinitialization functions (gABI, "Dynamic Section").
      if (shared_ && *target == o_preinit_array)
        return std::unexpected(std::format("{}: '{}' is unsupported in ELF shared output", o.name, s.name));
      s.output = *target;
      const bool writable = (s.flags & shf_write) != 0;
      for (std::size_t ri = 0; ri < s.relas.size(); ++ri) {
        const auto& r = s.relas[ri];
        if (r.type == r_none) continue;
        const auto where = [&] { return std::format("{}({}+{:#x})", o.name, s.name, r.offset); };
        if (symbol_dead(o, r.symbol))
          return std::unexpected(std::format("{}: relocation refers to a discarded section", where()));
        if (m_ == &aarch64_machine) {
          if (auto ok = scan_aarch64(oi, s, r); !ok) return ok;
          continue;
        }
        const bool local = r.symbol < o.first_global;
        const auto id = local ? 0 : o.globals[r.symbol - o.first_global];
        global* g = local ? nullptr : &globals_[id];
        const bool shared = g && g->st == state::shared;
        const got_key address_key = local ? got_key{1, oi, r.symbol} : got_key{0, id, 0};
        const got_key tls_key = local ? got_key{3, oi, r.symbol} : got_key{2, id, 0};
        switch (r.type) {
          case r_64:
            if (!shared) break;
            if (!writable)
              return std::unexpected(std::format("{}: absolute address of shared symbol '{}' in read-only data is unsupported",
                                                 where(), g->name));
            dyn_relocs_.push_back({0, m_->absolute, need_dynsym(id), r.addend});
            g->dynamic_abs = true;
            break;
          case r_pc32:
          case r_32:
          case r_32s:
          case r_pc64:
            if (!shared) break;
            if (g->shared->type == stt_func || g->shared->type == stt_gnu_ifunc)
              return std::unexpected(std::format("{}: a non-call reference to shared function '{}' is unsupported",
                                                 where(), g->name));
            if (g->shared->type == stt_tls)
              return std::unexpected(std::format("{}: shared TLS symbol '{}' is unsupported", where(), g->name));
            // The library's own references bind to its protected definition, never to a copy.
            if (g->shared->protected_visibility)
              return std::unexpected(std::format("{}: copy relocation against non-copyable protected symbol '{}'",
                                                 where(), g->name));
            if (!g->copy) {
              g->copy = true;
              copies_.push_back(id);
              need_dynsym(id);
            }
            break;
          case r_plt32:
            if (shared && g->plt < 0) {
              g->plt = static_cast<std::int32_t>(plt_.size());
              plt_.push_back(id);
              if (auto ok = need_got(address_key, g, false); !ok) return ok;
            }
            break;
          case r_gotpcrel:
          case r_gotpcrelx:
          case r_rex_gotpcrelx:
            if (auto ok = need_got(address_key, g); !ok) return ok;
            break;
          case r_gottpoff:
            if (auto ok = need_got(tls_key, g); !ok) return ok;
            break;
          case r_tlsgd:
          case r_tlsld: {
            if (shared) return std::unexpected(std::format("{}: shared TLS symbol '{}' is unsupported", where(), g->name));
            // The call to __tls_get_addr that follows is rewritten with this access.
            if (ri + 1 >= s.relas.size() || s.relas[ri + 1].type != r_plt32)
              return std::unexpected(std::format("{}: unsupported TLS general-dynamic code sequence", where()));
            ++ri;
            break;
          }
          case r_dtpoff32:
          case r_dtpoff64:
          case r_tpoff32:
          case r_gotoff64:
          case r_gotpc32:
          case r_size32:
          case r_size64:
            if (shared && r.type != r_size32 && r.type != r_size64)
              return std::unexpected(std::format("{}: relocation type {} against shared symbol '{}' is unsupported",
                                                 where(), r.type, g->name));
            break;
          default:
            return std::unexpected(std::format("{}: unsupported x86-64 relocation type {}", where(), r.type));
        }
      }
    }
  }
  // One copy serves every name a library gives the same object (environ and __environ), and the
  // executable exports each, so the library's own references bind to the copy too.
  std::vector<std::uint32_t> primaries;
  for (const auto id : copies_) {
    const auto& g = globals_[id];
    const auto same = std::ranges::find_if(primaries, [&](std::uint32_t p) {
      return globals_[p].library == g.library && globals_[p].shared->value == g.shared->value;
    });
    if (same == primaries.end()) primaries.push_back(id);
    else copy_aliases_.emplace_back(id, *same);
  }
  copies_ = std::move(primaries);
  for (const auto primary : copies_) {
    const auto library = globals_[primary].library;
    const auto value = globals_[primary].shared->value;
    for (const auto& e : libraries_[library].library.exports) {
      if (e.value != value || e.type == stt_func || e.type == stt_gnu_ifunc) continue;
      const auto id = intern(e.name);
      auto& alias = globals_[id];
      if (alias.st != state::shared || alias.library != library || alias.copy) continue;
      alias.copy = true;
      copy_aliases_.emplace_back(id, primary);
      need_dynsym(id);
    }
  }
  for (std::uint32_t id = 0; id < globals_.size(); ++id) {
    if (globals_[id].exported) need_dynsym(id);
  }
  if (finalizer_) {
    if (auto ok = need_got(got_key{0, cxa_finalize_, 0}, &globals_[cxa_finalize_]); !ok) return ok;
    ++relative_count_;  // its .fini_array entry
  }
  return {};
}

// aaelf64 §5.7's relocation types this linker applies.
namespace a64 {
enum : std::uint32_t {
  none = 0, abs64 = 257, abs32 = 258, abs16 = 259, prel64 = 260, prel32 = 261, prel16 = 262,
  movw_uabs_g0 = 263, movw_uabs_g0_nc = 264, movw_uabs_g1 = 265, movw_uabs_g1_nc = 266, movw_uabs_g2 = 267,
  movw_uabs_g2_nc = 268, movw_uabs_g3 = 269,
  adr_prel_lo21 = 274, adr_prel_pg_hi21 = 275, adr_prel_pg_hi21_nc = 276, add_abs_lo12_nc = 277,
  ldst8_abs_lo12_nc = 278, tstbr14 = 279, condbr19 = 280, jump26 = 282, call26 = 283, ldst16_abs_lo12_nc = 284,
  ldst32_abs_lo12_nc = 285, ldst64_abs_lo12_nc = 286, ldst128_abs_lo12_nc = 299, adr_got_page = 311,
  ld64_got_lo12_nc = 312,
  tlsie_adr_gottprel_page21 = 541, tlsie_ld64_gottprel_lo12_nc = 542,
  tlsle_movw_tprel_g2 = 544, tlsle_movw_tprel_g1 = 545, tlsle_movw_tprel_g1_nc = 546, tlsle_movw_tprel_g0 = 547,
  tlsle_movw_tprel_g0_nc = 548, tlsle_add_tprel_hi12 = 549, tlsle_add_tprel_lo12 = 550,
  tlsle_add_tprel_lo12_nc = 551, tlsle_ldst8_tprel_lo12 = 552, tlsle_ldst8_tprel_lo12_nc = 553,
  tlsle_ldst16_tprel_lo12 = 554, tlsle_ldst16_tprel_lo12_nc = 555, tlsle_ldst32_tprel_lo12 = 556,
  tlsle_ldst32_tprel_lo12_nc = 557, tlsle_ldst64_tprel_lo12 = 558, tlsle_ldst64_tprel_lo12_nc = 559,
  tlsdesc_adr_page21 = 562, tlsdesc_ld64_lo12 = 563, tlsdesc_add_lo12 = 564, tlsdesc_call = 569,
};
// The relocations of code and data that address a symbol without the GOT: against a shared
// object's data they need a copy in the executable.
constexpr bool direct(std::uint32_t type) {
  switch (type) {
    case abs64: case abs32: case abs16: case prel64: case prel32: case prel16: case adr_prel_lo21:
    case adr_prel_pg_hi21: case adr_prel_pg_hi21_nc: case add_abs_lo12_nc: case ldst8_abs_lo12_nc:
    case ldst16_abs_lo12_nc: case ldst32_abs_lo12_nc: case ldst64_abs_lo12_nc: case ldst128_abs_lo12_nc:
    case movw_uabs_g0: case movw_uabs_g0_nc: case movw_uabs_g1: case movw_uabs_g1_nc: case movw_uabs_g2:
    case movw_uabs_g2_nc: case movw_uabs_g3:
      return true;
    default: return false;
  }
}
}  // namespace a64

std::expected<void, std::string> linker::scan_aarch64(std::uint32_t oi, const section& s, const rela& r) {
  if (shared_) return scan_aarch64_shared(oi, s, r);
  const auto& o = objects_[oi];
  const auto where = [&] { return std::format("{}({}+{:#x})", o.name, s.name, r.offset); };
  const bool local = r.symbol < o.first_global;
  const auto id = local ? 0 : o.globals[r.symbol - o.first_global];
  global* g = local ? nullptr : &globals_[id];
  const bool shared = g && g->st == state::shared;
  const got_key address_key = local ? got_key{1, oi, r.symbol} : got_key{0, id, 0};
  const got_key tls_key = local ? got_key{3, oi, r.symbol} : got_key{2, id, 0};
  const bool shared_function = shared && (g->shared->type == stt_func || g->shared->type == stt_gnu_ifunc);
  if (shared && g->shared->type == stt_tls)
    return std::unexpected(std::format("{}: shared TLS symbol '{}' is unsupported", where(), g->name));
  switch (r.type) {
    case a64::none: return {};
    case a64::call26:
    case a64::jump26:
      if (shared && g->plt < 0) {
        g->plt = static_cast<std::int32_t>(plt_.size());
        plt_.push_back(id);
        return need_got(address_key, g, false);
      }
      return {};
    case a64::adr_got_page:
    case a64::ld64_got_lo12_nc:
      // A definition in the executable is addressed directly, as x86-64's static link relaxes
      // a GOT load (#2022).
      if (got_relaxed(g)) return {};
      if (r.addend != 0)
        return std::unexpected(std::format("{}: a GOT relocation of '{}' with a nonzero addend is unsupported", where(),
                                           g->name));
      return need_got(address_key, g);
    case a64::tlsie_adr_gottprel_page21:
    case a64::tlsie_ld64_gottprel_lo12_nc: return need_got(tls_key, g);
    case a64::abs64:
      if (shared_function || (shared && (s.flags & shf_write) != 0)) {
        if ((s.flags & shf_write) == 0)
          return std::unexpected(std::format("{}: absolute address of shared symbol '{}' in read-only data is unsupported",
                                             where(), g->name));
        dyn_relocs_.push_back({0, m_->absolute, need_dynsym(id), r.addend});
        g->dynamic_abs = true;
        return {};
      }
      break;
    case a64::tstbr14: case a64::condbr19:
    case a64::tlsle_movw_tprel_g2: case a64::tlsle_movw_tprel_g1: case a64::tlsle_movw_tprel_g1_nc:
    case a64::tlsle_movw_tprel_g0: case a64::tlsle_movw_tprel_g0_nc: case a64::tlsle_add_tprel_hi12:
    case a64::tlsle_add_tprel_lo12: case a64::tlsle_add_tprel_lo12_nc: case a64::tlsle_ldst8_tprel_lo12:
    case a64::tlsle_ldst8_tprel_lo12_nc: case a64::tlsle_ldst16_tprel_lo12: case a64::tlsle_ldst16_tprel_lo12_nc:
    case a64::tlsle_ldst32_tprel_lo12: case a64::tlsle_ldst32_tprel_lo12_nc: case a64::tlsle_ldst64_tprel_lo12:
    case a64::tlsle_ldst64_tprel_lo12_nc: case a64::tlsdesc_adr_page21: case a64::tlsdesc_ld64_lo12:
    case a64::tlsdesc_add_lo12: case a64::tlsdesc_call:
      if (shared)
        return std::unexpected(std::format("{}: relocation type {} against shared symbol '{}' is unsupported",
                                           where(), r.type, g->name));
      return {};
    default:
      if (!a64::direct(r.type)) return std::unexpected(std::format("{}: unsupported AArch64 relocation type {}", where(), r.type));
  }
  if (!shared) return {};
  if (shared_function)
    return std::unexpected(std::format("{}: a non-call reference to shared function '{}' is unsupported", where(), g->name));
  if (g->shared->protected_visibility)
    return std::unexpected(std::format("{}: copy relocation against non-copyable protected symbol '{}'", where(), g->name));
  if (!g->copy) {
    g->copy = true;
    copies_.push_back(id);
    need_dynsym(id);
  }
  return {};
}

// A shared object's relocations (aaelf64 §5.7, "Dynamic relocations"). A call to a name another
// module can replace goes through a PLT entry, whose GOT slot takes a JUMP_SLOT relocation, and
// a GOT access takes a GLOB_DAT one; a hidden or local name is reached directly, a GOT access
// relaxed to ADRP and ADD. An absolute address in data takes an ABS64 relocation of the symbol,
// or a RELATIVE one when the symbol is this object's own. Code compiled for a fixed address
// cannot be placed anywhere, and is refused.
std::expected<void, std::string> linker::scan_aarch64_shared(std::uint32_t oi, const section& s, const rela& r) {
  const auto& o = objects_[oi];
  const auto where = [&] { return std::format("{}({}+{:#x})", o.name, s.name, r.offset); };
  const bool local = r.symbol < o.first_global;
  const auto id = local ? 0 : o.globals[r.symbol - o.first_global];
  global* g = local ? nullptr : &globals_[id];
  const bool replaceable = g && preemptible(*g);
  const auto name = [&] { return local ? std::string_view(o.symbols[r.symbol].name) : g->name; };
  switch (r.type) {
    case a64::none: return {};
    case a64::call26:
    case a64::jump26:
      if (replaceable && g->plt < 0) {
        g->plt = static_cast<std::int32_t>(plt_.size());
        plt_.push_back(id);
        return need_got(got_key{0, id, 0}, g, false);
      }
      return {};
    case a64::adr_got_page:
    case a64::ld64_got_lo12_nc:
      if (got_relaxed(g)) return {};
      if (r.addend != 0)
        return std::unexpected(std::format("{}: a GOT relocation of '{}' with a nonzero addend is unsupported", where(),
                                           g->name));
      return need_got(got_key{0, id, 0}, g);
    case a64::abs64:
      // The loader writes the address, so the data must be writable (no DT_TEXTREL).
      if ((s.flags & shf_write) == 0)
        return std::unexpected(std::format("{}: the absolute address of '{}' in read-only data is unsupported in ELF "
                                           "shared output", where(), name()));
      if (relative_abs64(g)) {
        ++relative_count_;
      } else if (!absent(g)) {
        dyn_relocs_.push_back({0, m_->absolute, need_dynsym(id), r.addend});
        g->dynamic_abs = true;
      }
      return {};
    case a64::prel64: case a64::prel32: case a64::prel16:
      // Frame descriptions and their tables describe this object's own code.
      if (replaceable && !s.eh_frame && output_for(s) != o_gcc_except)
        return std::unexpected(std::format("{}: relocation type {} of default-visible symbol '{}' is unsupported in "
                                           "ELF shared output", where(), r.type, name()));
      if (g && g->st == state::undefined)
        return std::unexpected(std::format("{}: relocation type {} of undefined symbol '{}' is unsupported in ELF "
                                           "shared output", where(), r.type, name()));
      return {};
    case a64::tlsie_adr_gottprel_page21: case a64::tlsie_ld64_gottprel_lo12_nc:
    case a64::tlsle_movw_tprel_g2: case a64::tlsle_movw_tprel_g1: case a64::tlsle_movw_tprel_g1_nc:
    case a64::tlsle_movw_tprel_g0: case a64::tlsle_movw_tprel_g0_nc: case a64::tlsle_add_tprel_hi12:
    case a64::tlsle_add_tprel_lo12: case a64::tlsle_add_tprel_lo12_nc: case a64::tlsle_ldst8_tprel_lo12:
    case a64::tlsle_ldst8_tprel_lo12_nc: case a64::tlsle_ldst16_tprel_lo12: case a64::tlsle_ldst16_tprel_lo12_nc:
    case a64::tlsle_ldst32_tprel_lo12: case a64::tlsle_ldst32_tprel_lo12_nc: case a64::tlsle_ldst64_tprel_lo12:
    case a64::tlsle_ldst64_tprel_lo12_nc: case a64::tlsdesc_adr_page21: case a64::tlsdesc_ld64_lo12:
    case a64::tlsdesc_add_lo12: case a64::tlsdesc_call:
      return std::unexpected(std::format("{}: thread-local storage ('{}') is unsupported in ELF shared output", where(),
                                         name()));
    case a64::adr_prel_lo21: case a64::adr_prel_pg_hi21: case a64::adr_prel_pg_hi21_nc: case a64::add_abs_lo12_nc:
    case a64::ldst8_abs_lo12_nc: case a64::ldst16_abs_lo12_nc: case a64::ldst32_abs_lo12_nc:
    case a64::ldst64_abs_lo12_nc: case a64::ldst128_abs_lo12_nc: case a64::tstbr14: case a64::condbr19:
      if (replaceable || (g && g->st == state::undefined))
        return std::unexpected(std::format("{}: relocation type {} of default-visible symbol '{}' is unsupported in "
                                           "ELF shared output; compile with -fPIC", where(), r.type, name()));
      return {};
    default:
      return std::unexpected(std::format("{}: relocation type {} is unsupported in ELF shared output; compile with "
                                         "-fPIC", where(), r.type));
  }
}

std::expected<void, std::string> linker::apply_aarch64(bytes& image, std::uint32_t oi, const section& s, const rela& r,
                                                       std::uint64_t S, std::uint64_t got_address) {
  const auto& o = objects_[oi];
  const auto where = [&] { return std::format("{}({}+{:#x})", o.name, s.name, r.offset); };
  const bool local = r.symbol < o.first_global;
  const auto id = local ? 0 : o.globals[r.symbol - o.first_global];
  const global* g = local ? nullptr : &globals_[id];
  const auto p = s.address + r.offset;
  const auto at = p - base_;
  const auto A = static_cast<std::uint64_t>(r.addend);
  const auto got_of = [&](std::uint32_t kind) {
    const got_key key = local ? got_key{kind + 1, oi, r.symbol} : got_key{kind, id, 0};
    return got_address + got_entry * got_index_.at(key);
  };
  const auto overflow = [&] {
    return std::unexpected(std::format("{}: the value of relocation type {} does not fit its field", where(), r.type));
  };
  if (at + (r.type == a64::abs64 || r.type == a64::prel64 ? 8 : 4) > image.size())
    return std::unexpected(std::format("{}: relocation outside the image", where()));
  const auto insn = load<std::uint32_t>(image, at);
  const auto set = [&](std::uint32_t word) { store(image, at, 4, word); };
  const auto fits = [](std::int64_t v, unsigned bits) {
    return v >= -(std::int64_t{1} << (bits - 1)) && v < (std::int64_t{1} << (bits - 1));
  };
  // Fields of ADRP and ADR (immlo:immhi), the 12-bit immediate of ADD and of loads and stores
  // scaled by their access size, the branch offsets, and the 16 bits of MOVZ and MOVK.
  const auto adr = [&](std::uint64_t v) { return (insn & 0x9f00001f) | (v & 3) << 29 | ((v >> 2) & 0x7ffff) << 5; };
  const auto imm12 = [&](std::uint64_t v) { return (insn & ~(0xfffu << 10)) | static_cast<std::uint32_t>(v & 0xfff) << 10; };
  const auto scaled = [&](std::uint64_t v) -> std::expected<std::uint32_t, std::string> {
    std::uint32_t scale = 0;
    if ((insn & 0x3b000000) == 0x39000000) {
      const std::uint32_t size = insn >> 30;
      scale = (insn >> 26 & 1) && (insn >> 23 & 1) && size == 0 ? 4 : size;
    }
    if ((v & 0xfff) % (1u << scale) != 0)
      return std::unexpected(std::format("{}: the address is not aligned to the access size", where()));
    return imm12((v & 0xfff) >> scale);
  };
  const auto movw = [&](std::uint64_t v, unsigned shift) { return (insn & ~(0xffffu << 5)) | static_cast<std::uint32_t>((v >> shift) & 0xffff) << 5; };
  const auto page_delta = [&](std::uint64_t target) {
    return static_cast<std::int64_t>((target & ~std::uint64_t{0xfff}) - (p & ~std::uint64_t{0xfff})) >> 12;
  };
  const auto TP = [&] { return tpoff(S) + A; };
  switch (r.type) {
    case a64::none: return {};
    case a64::abs64:
      // As the scan decided, by the symbol and this section: a function's address, or any in
      // writable data, the loader writes; read-only data holds the copy's address. In a shared
      // object the loader writes every address, of a symbol another module may define, or
      // relative to where it places this one.
      if (relative_abs64(g)) {
        relatives_.emplace_back(p, S + A);
        store(image, at, 8, S + A);
      } else if (g && ((g->st == state::shared &&
                        (g->shared->type == stt_func || g->shared->type == stt_gnu_ifunc || (s.flags & shf_write) != 0)) ||
                       (shared_ && g->dynamic_abs))) {
        // The loader writes S + A; the count of these matches the scan's order.
        auto it = std::ranges::find_if(dyn_relocs_, [&](const dyn_reloc& d) {
          return d.type == m_->absolute && d.address == 0 && d.dynsym == static_cast<std::uint32_t>(g->dynsym) && d.addend == r.addend;
        });
        if (it == dyn_relocs_.end()) return std::unexpected(std::format("{}: lost dynamic relocation", where()));
        it->address = p;
        store(image, at, 8, 0);
      } else {
        store(image, at, 8, S + A);
      }
      return {};
    case a64::abs32: {
      const auto v = static_cast<std::int64_t>(S + A);
      if (v < std::numeric_limits<std::int32_t>::min() || v > std::numeric_limits<std::uint32_t>::max()) return overflow();
      store(image, at, 4, S + A);
      return {};
    }
    case a64::abs16: {
      const auto v = static_cast<std::int64_t>(S + A);
      if (v < std::numeric_limits<std::int16_t>::min() || v > std::numeric_limits<std::uint16_t>::max()) return overflow();
      store(image, at, 2, S + A);
      return {};
    }
    case a64::prel64: store(image, at, 8, S + A - p); return {};
    case a64::prel32: {
      const auto v = static_cast<std::int64_t>(S + A - p);
      if (v < std::numeric_limits<std::int32_t>::min() || v > std::numeric_limits<std::uint32_t>::max()) return overflow();
      store(image, at, 4, S + A - p);
      return {};
    }
    case a64::prel16: {
      const auto v = static_cast<std::int64_t>(S + A - p);
      if (v < std::numeric_limits<std::int16_t>::min() || v > std::numeric_limits<std::uint16_t>::max()) return overflow();
      store(image, at, 2, S + A - p);
      return {};
    }
    case a64::call26:
    case a64::jump26: {
      // A call to an undefined weak function, as crti.o's to __gmon_start__, does nothing. A call
      // the loader binds goes to the symbol's PLT entry.
      const bool absent = g && g->st == state::undefined && g->plt < 0;
      const auto to = g && g->plt >= 0 ? outs_[o_plt].address + static_cast<std::uint64_t>(g->plt) * m_->plt_entry : S;
      const auto d = absent ? 4 : static_cast<std::int64_t>(to + A - p);
      if (d % 4 != 0 || !fits(d, 28)) return overflow();
      set((insn & 0xfc000000) | (static_cast<std::uint32_t>(d >> 2) & 0x03ffffff));
      return {};
    }
    case a64::condbr19: {
      const auto d = static_cast<std::int64_t>(S + A - p);
      if (d % 4 != 0 || !fits(d, 21)) return overflow();
      set((insn & ~(0x7ffffu << 5)) | (static_cast<std::uint32_t>(d >> 2) & 0x7ffff) << 5);
      return {};
    }
    case a64::tstbr14: {
      const auto d = static_cast<std::int64_t>(S + A - p);
      if (d % 4 != 0 || !fits(d, 16)) return overflow();
      set((insn & ~(0x3fffu << 5)) | (static_cast<std::uint32_t>(d >> 2) & 0x3fff) << 5);
      return {};
    }
    case a64::adr_prel_lo21: {
      const auto d = static_cast<std::int64_t>(S + A - p);
      if (!fits(d, 21)) return overflow();
      set(adr(static_cast<std::uint64_t>(d)));
      return {};
    }
    case a64::adr_prel_pg_hi21:
    case a64::adr_prel_pg_hi21_nc: {
      const auto pages = page_delta(S + A);
      if (r.type == a64::adr_prel_pg_hi21 && !fits(pages, 21)) return overflow();
      set(adr(static_cast<std::uint64_t>(pages)));
      return {};
    }
    case a64::adr_got_page: {
      // A relaxed GOT access (#2022): ADRP of the symbol's own page.
      const auto pages = page_delta(got_relaxed(g) ? S + A : got_of(0) + A);
      if (!fits(pages, 21)) return overflow();
      set(adr(static_cast<std::uint64_t>(pages)));
      return {};
    }
    case a64::tlsie_adr_gottprel_page21: {
      const auto pages = page_delta(got_of(2) + A);
      if (!fits(pages, 21)) return overflow();
      set(adr(static_cast<std::uint64_t>(pages)));
      return {};
    }
    case a64::ld64_got_lo12_nc:
      if (got_relaxed(g)) {
        // LDR Xt, [Xn, #slot] becomes ADD Xt, Xn, #:lo12:symbol (Arm ARM C6.2.4 and C6.2.132).
        if ((insn & 0xffc00000) != 0xf9400000 || (insn & 0x1f) == 31)
          return std::unexpected(std::format("{}: R_AARCH64_LD64_GOT_LO12_NC is not on a 64-bit LDR", where()));
        set(0x91000000u | (insn & 0x3ffu) | static_cast<std::uint32_t>((S + A) & 0xfff) << 10);
        return {};
      }
      set(imm12(((got_of(0) + A) & 0xfff) >> 3));
      return {};
    case a64::tlsie_ld64_gottprel_lo12_nc: set(imm12(((got_of(2) + A) & 0xfff) >> 3)); return {};
    case a64::add_abs_lo12_nc: set(imm12(S + A)); return {};
    case a64::ldst8_abs_lo12_nc: case a64::ldst16_abs_lo12_nc: case a64::ldst32_abs_lo12_nc:
    case a64::ldst64_abs_lo12_nc: case a64::ldst128_abs_lo12_nc: {
      auto word = scaled(S + A);
      if (!word) return std::unexpected(word.error());
      set(*word);
      return {};
    }
    // The forms without _NC check that the value fits the bits they place (aaelf64 §5.7): below
    // 2^16, 2^32 or 2^48 for the MOVW groups G0, G1 and G2, below 2^12 for the low 12 bits a TLS
    // offset's ADD or load or store takes whole.
    case a64::movw_uabs_g0: case a64::movw_uabs_g1: case a64::movw_uabs_g2:
    case a64::tlsle_movw_tprel_g0: case a64::tlsle_movw_tprel_g1: case a64::tlsle_movw_tprel_g2: {
      const bool tls = r.type >= a64::tlsle_movw_tprel_g2;
      const unsigned group = tls ? (r.type == a64::tlsle_movw_tprel_g0 ? 0 : r.type == a64::tlsle_movw_tprel_g1 ? 1 : 2)
                                 : (r.type == a64::movw_uabs_g0 ? 0 : r.type == a64::movw_uabs_g1 ? 1 : 2);
      const auto x = tls ? TP() : S + A;
      if (x >= (std::uint64_t{1} << (16 * (group + 1)))) return overflow();
      set(movw(x, 16 * group));
      return {};
    }
    case a64::movw_uabs_g0_nc: set(movw(S + A, 0)); return {};
    case a64::movw_uabs_g1_nc: set(movw(S + A, 16)); return {};
    case a64::movw_uabs_g2_nc: set(movw(S + A, 32)); return {};
    case a64::movw_uabs_g3: set(movw(S + A, 48)); return {};
    // Local-exec TLS: the thread pointer's offset of the variable, a link-time constant.
    case a64::tlsle_movw_tprel_g1_nc: set(movw(TP(), 16)); return {};
    case a64::tlsle_movw_tprel_g0_nc: set(movw(TP(), 0)); return {};
    case a64::tlsle_add_tprel_hi12:
      if (TP() >= (std::uint64_t{1} << 24)) return overflow();
      set(imm12(TP() >> 12));
      return {};
    case a64::tlsle_add_tprel_lo12:
      if (TP() >= (std::uint64_t{1} << 12)) return overflow();
      set(imm12(TP()));
      return {};
    case a64::tlsle_add_tprel_lo12_nc: set(imm12(TP())); return {};
    case a64::tlsle_ldst8_tprel_lo12: case a64::tlsle_ldst16_tprel_lo12: case a64::tlsle_ldst32_tprel_lo12:
    case a64::tlsle_ldst64_tprel_lo12:
      if (TP() >= (std::uint64_t{1} << 12)) return overflow();
      [[fallthrough]];
    case a64::tlsle_ldst8_tprel_lo12_nc: case a64::tlsle_ldst16_tprel_lo12_nc: case a64::tlsle_ldst32_tprel_lo12_nc:
    case a64::tlsle_ldst64_tprel_lo12_nc: {
      auto word = scaled(TP());
      if (!word) return std::unexpected(word.error());
      set(*word);
      return {};
    }
    // A TLS descriptor sequence (adrp x0; ldr x1, [x0]; add x0, x0; blr x1) relaxes to the local
    // exec one: movz x0, #tprel_g1, lsl #16; movk x0, #tprel_g0_nc; nop; nop. Its result in x0
    // is then the thread pointer's offset, as the descriptor's function returns it.
    case a64::tlsdesc_adr_page21:
      if (TP() >= (std::uint64_t{1} << 32)) return overflow();
      set(0xd2a00000u | static_cast<std::uint32_t>((TP() >> 16) & 0xffff) << 5);
      return {};
    case a64::tlsdesc_ld64_lo12: set(0xf2800000u | static_cast<std::uint32_t>(TP() & 0xffff) << 5); return {};
    case a64::tlsdesc_add_lo12:
    case a64::tlsdesc_call: set(0xd503201fu); return {};
    default: return std::unexpected(std::format("{}: unsupported AArch64 relocation type {}", where(), r.type));
  }
}

std::expected<bytes, std::string> linker::run() {
  if (shared_) {
    if (opts_.soname->empty() || opts_.soname->contains('/') || opts_.soname->contains('\0'))
      return std::unexpected("ELF shared output needs a nonempty, slash-free SONAME");
  } else if (!opts_.interpreter.starts_with('/') || opts_.interpreter.contains('\0')) {
    return std::unexpected("hosted ELF linking requires an absolute interpreter path");
  }
  if (auto r = resolve(); !r) return std::unexpected(r.error());
  obj::module_pairings pairings;
  for (const auto& object : objects_)
    for (const auto& symbol : object.symbols) {
      if (symbol.type == stt_file || symbol.type == stt_section) continue;
      if (auto error = pairings.add(object.name, symbol.name,
                                    symbol.bind == stb_local && symbol.shndx != shn_undef &&
                                    symbol.shndx < object.sections.size()))
        return std::unexpected(std::move(*error));
    }
  if (auto error = pairings.check()) return std::unexpected(std::move(*error));
  if (!m_) return std::unexpected("hosted ELF linking requires an object");
  if (shared_ && m_ != &aarch64_machine)
    return std::unexpected("this linker writes AArch64 shared objects; x86-64 ones are leaf shared objects (#391)");
  if (auto s = scan(); !s) return std::unexpected(s.error());
  return emit();
}

std::expected<bytes, std::string> linker::emit() {
  // -- Collect input sections into outputs, in input order (init arrays by priority).
  for (std::uint32_t oi = 0; oi < objects_.size(); ++oi) {
    auto& o = objects_[oi];
    for (std::uint32_t si = 0; si < o.sections.size(); ++si) {
      const auto& s = o.sections[si];
      if (!s.live) continue;
      outs_[s.output].inputs.emplace_back(oi, si);
    }
  }
  for (auto kind : {o_init_array, o_fini_array, o_preinit_array}) {
    std::ranges::stable_sort(outs_[kind].inputs, {}, [&](const auto& ref) {
      return init_priority(objects_[ref.first].sections[ref.second].name);
    });
  }

  // -- Dynamic metadata sizes.
  struct needed_library { std::uint32_t library; std::uint32_t name; };
  bytes dynstr{0};
  std::unordered_map<std::string_view, std::uint32_t> dynstr_index;
  const auto add_string = [&](std::string_view s) {
    const auto [it, inserted] = dynstr_index.try_emplace(s, static_cast<std::uint32_t>(dynstr.size()));
    if (inserted) {
      dynstr.insert(dynstr.end(), s.begin(), s.end());
      dynstr.push_back(0);
    }
    return it->second;
  };
  std::vector<needed_library> needed;
  for (std::uint32_t li = 0; li < libraries_.size(); ++li) {
    auto& l = libraries_[li];
    for (const auto id : dynsyms_)
      if (globals_[id].st == state::shared && globals_[id].library == li) l.used = true;
    if (l.as_needed && !l.used) continue;
    if (std::ranges::any_of(needed, [&](const needed_library& n) { return libraries_[n.library].library.soname == l.library.soname; }))
      continue;
    needed.push_back({li, add_string(l.library.soname)});
  }
  for (const auto id : dynsyms_) add_string(globals_[id].name);
  const auto soname = shared_ ? add_string(*opts_.soname) : 0;
  // Version needs: one Verneed per library with versioned imports, one Vernaux per version.
  struct version_need { std::uint32_t library; std::vector<std::pair<std::string_view, std::uint16_t>> versions; };
  std::vector<version_need> verneed;
  std::vector<std::uint16_t> versym(dynsyms_.size() + 1, 1);
  versym[0] = 0;
  std::uint16_t next_version = 2;
  for (std::size_t i = 0; i < dynsyms_.size(); ++i) {
    const auto& g = globals_[dynsyms_[i]];
    if (g.st != state::shared || g.shared->version.empty()) continue;
    auto need = std::ranges::find(verneed, g.library, &version_need::library);
    if (need == verneed.end()) {
      verneed.push_back(version_need{g.library, {}});
      need = verneed.end() - 1;
    }
    auto version = std::ranges::find(need->versions, std::string_view(g.shared->version),
                                     &std::pair<std::string_view, std::uint16_t>::first);
    if (version == need->versions.end()) {
      need->versions.emplace_back(g.shared->version, next_version++);
      version = need->versions.end() - 1;
    }
    versym[i + 1] = version->second;
    add_string(libraries_[g.library].library.soname);
    add_string(g.shared->version);
  }
  for (const auto& id : copies_) {
    if (globals_[id].shared->size == 0)
      return std::unexpected(std::format("copy relocation for '{}' needs a nonzero symbol size", globals_[id].name));
  }
  std::uint64_t verneed_size = 0;
  for (const auto& n : verneed) verneed_size += 16 + 16 * n.versions.size();

  // A shared object's PLT slots take JUMP_SLOT relocations, in their own table.
  for (auto& slot : got_) {
    if (slot.dynsym < 0) continue;
    const bool jump = shared_ && !slot.address;
    auto& relocs = jump ? plt_relocs_ : dyn_relocs_;
    slot.reloc = relocs.size();
    relocs.push_back({0, jump ? m_->jump_slot : m_->glob_dat, static_cast<std::uint32_t>(slot.dynsym), 0});
  }
  for (const auto id : copies_) dyn_relocs_.push_back({0, m_->copy, static_cast<std::uint32_t>(globals_[id].dynsym), 0});

  const auto symbol_count = dynsyms_.size() + 1;
  const std::uint32_t buckets = static_cast<std::uint32_t>(std::max<std::size_t>(1, symbol_count / 2 | 1));
  outs_[o_interp].size = shared_ ? 0 : opts_.interpreter.size() + 1;
  outs_[o_hash].size = 4 * (2 + buckets + symbol_count);
  outs_[o_dynsym].size = sym_size * symbol_count;
  outs_[o_dynstr].size = dynstr.size();
  outs_[o_versym].size = verneed.empty() ? 0 : 2 * symbol_count;
  outs_[o_verneed].size = verneed_size;
  outs_[o_rela_dyn].size = rela_size * (relative_count_ + dyn_relocs_.size());
  outs_[o_rela_plt].size = rela_size * plt_relocs_.size();
  outs_[o_plt].size = m_->plt_entry * plt_.size();
  outs_[o_got].size = got_entry * got_.size();

  // Exception-frame header: a binary search table when every CIE uses a decodable FDE encoding.
  std::size_t fde_count = 0;
  for (const auto& [oi, si] : outs_[o_eh_frame].inputs) {
    const auto contents = objects_[oi].sections[si].contents();
    for (std::size_t at = 0; at + 8 <= contents.size(); at += 4 + load<std::uint32_t>(contents, at))
      if (load<std::uint32_t>(contents, at + 4) != 0) ++fde_count;
  }
  const bool has_eh_frame = !outs_[o_eh_frame].inputs.empty();
  outs_[o_eh_frame_hdr].size = has_eh_frame ? 12 + 8 * fde_count : 0;

  // .dynamic entries, counted before layout.
  const bool has_init = globals_.size() && names_.contains("_init") && globals_[names_.at("_init")].st == state::defined;
  const bool has_fini = globals_.size() && names_.contains("_fini") && globals_[names_.at("_fini")].st == state::defined;
  // A shared object has DT_SONAME where an executable has DT_DEBUG.
  std::size_t dynamic_entries = needed.size() + 12 + (has_init ? 1 : 0) + (has_fini ? 1 : 0) + (verneed.empty() ? 0 : 3) +
                                (plt_relocs_.empty() ? 0 : 4);
  const auto has_array = [&](out kind) { return !outs_[kind].inputs.empty() || (kind == o_fini_array && finalizer_); };
  for (auto kind : {o_preinit_array, o_init_array, o_fini_array})
    if (has_array(kind)) dynamic_entries += 2;
  outs_[o_dynamic].size = dyn_size * dynamic_entries;

  // -- Layout. Input sections first, synthetic sizes are known.
  for (auto& out : outs_) {
    for (const auto& [oi, si] : out.inputs) out.align = std::max(out.align, objects_[oi].sections[si].align);
  }
  // The synthetic .bss tail holds common symbols, copy-relocated data and __dso_handle.
  std::vector<std::pair<std::uint32_t, std::uint64_t>> tail_offsets;  // global id, offset
  for (const auto id : commons_) {
    auto& g = globals_[id];
    bss_tail_ = align_up(bss_tail_, g.common_align);
    tail_offsets.emplace_back(id, bss_tail_);
    bss_tail_ += g.common_size;
    bss_tail_align_ = std::max(bss_tail_align_, g.common_align);
  }
  for (const auto id : copies_) {
    auto& g = globals_[id];
    const auto align = std::min<std::uint64_t>(std::uint64_t{1} << std::min(std::countr_zero(g.shared->value | 32), 5), 32);
    bss_tail_ = align_up(bss_tail_, align);
    tail_offsets.emplace_back(id, bss_tail_);
    bss_tail_ += g.shared->size;
    bss_tail_align_ = std::max(bss_tail_align_, align);
  }
  if (needs_dso_handle_) {
    bss_tail_ = align_up(bss_tail_, 8);
    dso_handle_ = bss_tail_;
    bss_tail_ += 8;
  }
  outs_[o_bss].align = std::max(outs_[o_bss].align, bss_tail_align_);
  if (finalizer_) {
    outs_[o_fini_array].align = std::max<std::uint64_t>(outs_[o_fini_array].align, 8);
    outs_[o_text].align = std::max<std::uint64_t>(outs_[o_text].align, 4);
  }
  // The TLS block starts aligned to its strictest member, so TP offsets are link-time constants.
  outs_[o_tdata].align = outs_[o_tbss].align = std::max(outs_[o_tdata].align, outs_[o_tbss].align);

  const bool has_tls = !outs_[o_tdata].inputs.empty() || !outs_[o_tbss].inputs.empty();
  // A shared object has no PT_PHDR or PT_INTERP.
  const std::uint16_t phnum = static_cast<std::uint16_t>((shared_ ? 5 : 7) + (has_tls ? 1 : 0) + (has_eh_frame ? 1 : 0));
  std::uint64_t address = base_ + ehdr_size + phnum * phdr_size;
  std::array<std::uint64_t, 3> segment_start{base_, 0, 0}, segment_file_end{}, segment_end{};
  std::uint64_t bss_start = 0;
  for (std::uint8_t k = 0; k < o_count; ++k) {
    auto& out = outs_[k];
    if (k == first_rx || k == first_rw) {
      const auto segment = k == first_rx ? 1 : 2;
      segment_file_end[segment - 1] = segment_end[segment - 1] = address;
      address = align_up(address, m_->page_size);
      segment_start[segment] = address;
    }
    address = align_up(address, out.align);
    out.address = address;
    std::uint64_t at = address;
    // The finalizer's entry runs last: the loader calls .fini_array's functions in reverse order.
    if (k == o_fini_array && finalizer_) at += 8;
    for (const auto& [oi, si] : out.inputs) {
      auto& s = objects_[oi].sections[si];
      at = align_up(at, s.align);
      s.address = at;
      at += s.size;
    }
    if (k == o_text && finalizer_) {
      at = align_up(at, 4);
      finalizer_address_ = at;
      at += finalizer_size;
    }
    if (k == o_bss) {
      bss_start = out.address;
      at = align_up(at, bss_tail_align_);
      bss_tail_offset_ = at;
      at += bss_tail_;
    }
    if (out.inputs.empty() && k != o_bss) at += out.size;
    if (k == o_eh_frame && !out.inputs.empty()) at += 4;  // the zero terminator
    out.size = at - out.address;
    if (k == o_tdata) tls_start_ = out.address;
    if (k == o_tbss) {
      // .tbss occupies TLS block space, not image space; the next section starts at the same address.
      tls_size_ = at - tls_start_;
      tls_align_ = std::max(outs_[o_tdata].align, outs_[o_tbss].align);
      continue;
    }
    address = at;
  }
  if (!has_tls) tls_size_ = 0;
  segment_file_end[2] = bss_start;
  segment_end[2] = address;
  const auto file_size = bss_start - base_;
  if (address > (std::uint64_t{1} << 31)) return std::unexpected("hosted ELF image exceeds 2 GiB");

  // -- Symbol addresses.
  const auto& sections_of = [&](std::uint32_t oi) -> const object& { return objects_[oi]; };
  const auto symbol_address = [&](const object& o, const symbol& s) -> std::uint64_t {
    if (s.shndx == sym_abs) return s.value;
    if (s.shndx == shn_undef || s.shndx >= reserved) return 0;
    return o.sections[s.shndx].address + s.value;
  };
  for (const auto& [id, offset] : tail_offsets) globals_[id].address = bss_tail_offset_ + offset;
  for (const auto& [alias, copy] : copy_aliases_) globals_[alias].address = globals_[copy].address;
  // An executable's calls and addresses of a shared function use its PLT entry; a shared object's
  // own definitions keep their addresses.
  for (std::uint32_t pi = 0; pi < plt_.size(); ++pi)
    if (globals_[plt_[pi]].st == state::shared) globals_[plt_[pi]].address = outs_[o_plt].address + pi * m_->plt_entry;
  const auto got_address = outs_[o_got].address;
  const auto dso_handle = bss_tail_offset_ + dso_handle_;
  for (auto& g : globals_) {
    switch (g.st) {
      case state::defined: g.address = symbol_address(sections_of(g.object), objects_[g.object].symbols[g.symbol]); break;
      case state::synthetic: {
        const auto n = g.name;
        g.address = n == "_GLOBAL_OFFSET_TABLE_" ? got_address
                    : n == "__dso_handle" ? dso_handle
                    : n == "_DYNAMIC" ? outs_[o_dynamic].address
                    : n == "__init_array_start" ? outs_[o_init_array].address
                    : n == "__init_array_end" ? outs_[o_init_array].address + outs_[o_init_array].size
                    : n == "__fini_array_start" ? outs_[o_fini_array].address
                    : n == "__fini_array_end" ? outs_[o_fini_array].address + outs_[o_fini_array].size
                    : n == "__preinit_array_start" ? outs_[o_preinit_array].address
                    : n == "__preinit_array_end" ? outs_[o_preinit_array].address + outs_[o_preinit_array].size
                    : n == "__ehdr_start" || n == "__executable_start" ? base_
                    : n == "_etext" || n == "etext" || n == "__etext" ? segment_end[1]
                    : n == "_edata" || n == "edata" || n == "__bss_start" ? bss_start
                    : n == "__GNU_EH_FRAME_HDR" ? outs_[o_eh_frame_hdr].address
                                                : segment_end[2];
        break;
      }
      default: break;
    }
  }
  const auto target_address = [&](std::uint32_t oi, std::uint32_t index) -> std::uint64_t {
    const auto& o = objects_[oi];
    if (index < o.first_global) {
      const auto& s = o.symbols[index];
      return s.type == stt_section ? o.sections[s.shndx].address : symbol_address(o, s);
    }
    const auto& g = globals_[o.globals[index - o.first_global]];
    if (g.st == state::shared && !g.copy) return g.plt >= 0 ? g.address : 0;
    return g.address;
  };

  // GOT contents.
  for (auto& slot : got_) {
    switch (slot.key.kind) {
      case 0: slot.value = slot.dynsym >= 0 ? 0 : globals_[slot.key.object].address; break;
      case 1: slot.value = target_address(slot.key.object, slot.key.symbol); break;
      case 2: slot.value = tpoff(globals_[slot.key.object].address); break;
      case 3: slot.value = tpoff(target_address(slot.key.object, slot.key.symbol)); break;
    }
  }

  // -- Write the image.
  bytes image(file_size);
  // Padding in .init and .fini is executed (crti.o's prologue falls through to crtn.o's epilogue);
  // padding in code is not: x86-64 fills it with INT3, AArch64 with zero, a permanently
  // undefined instruction (UDF #0).
  for (auto k : {o_init, o_fini})
    for (std::uint64_t at = 0; at + 4 <= outs_[k].size; at += 4)
      store(image, outs_[k].address - base_ + at, 4, m_->code_fill);
  for (auto k : {o_plt, o_text})
    std::fill_n(image.begin() + (outs_[k].address - base_), outs_[k].size, m_ == &x86_64_machine ? 0xcc : 0);
  for (const auto& out : outs_) {
    for (const auto& [oi, si] : out.inputs) {
      const auto& s = objects_[oi].sections[si];
      if (s.type == sht_nobits) continue;
      std::ranges::copy(s.contents(), image.begin() + (s.address - base_));
    }
  }

  // Relocations.
  std::size_t dyn_abs = 0;
  for (std::uint32_t oi = 0; oi < objects_.size(); ++oi) {
    const auto& o = objects_[oi];
    for (const auto& s : o.sections) {
      if (!s.live) continue;
      for (std::size_t ri = 0; ri < s.relas.size(); ++ri) {
        const auto& r = s.relas[ri];
        if (r.type == r_none) continue;
        const auto p = s.address + r.offset;
        const auto at = p - base_;
        const auto where = [&] { return std::format("{}({}+{:#x})", o.name, s.name, r.offset); };
        const bool local = r.symbol < o.first_global;
        const auto id = local ? 0 : o.globals[r.symbol - o.first_global];
        const global* g = local ? nullptr : &globals_[id];
        const auto S = target_address(oi, r.symbol);
        const auto A = static_cast<std::uint64_t>(r.addend);
        const auto got_of = [&](std::uint32_t kind) {
          const got_key key = local ? got_key{kind + 1, oi, r.symbol} : got_key{kind, id, 0};
          return got_address + got_entry * got_index_.at(key);
        };
        const auto put = [&](std::size_t width, std::uint64_t value, int sign) -> std::expected<void, std::string> {
          // sign: 1 signed 32-bit, 0 unsigned 32-bit, -1 unchecked.
          if (width == 4 && sign == 1 && static_cast<std::int64_t>(value) != static_cast<std::int32_t>(value))
            return std::unexpected(std::format("{}: relocation type {} overflows", where(), r.type));
          if (width == 4 && sign == 0 && value > std::numeric_limits<std::uint32_t>::max())
            return std::unexpected(std::format("{}: relocation type {} overflows", where(), r.type));
          if (at + width > image.size()) return std::unexpected(std::format("{}: relocation outside the image", where()));
          store(image, at, width, value);
          return {};
        };
        std::expected<void, std::string> done;
        if (m_ == &aarch64_machine) {
          if (auto ok = apply_aarch64(image, oi, s, r, S, got_address); !ok) return std::unexpected(ok.error());
          continue;
        }
        switch (r.type) {
          case r_64:
            if (g && g->dynamic_abs && g->st == state::shared) {
              // The loader writes S + A; the count of these matches the scan's order.
              for (; dyn_abs < dyn_relocs_.size() && dyn_relocs_[dyn_abs].type != m_->absolute; ++dyn_abs) {}
              dyn_relocs_[dyn_abs++].address = p;
              done = put(8, 0, -1);
            } else {
              done = put(8, S + A, -1);
            }
            break;
          case r_pc32:
          case r_plt32: done = put(4, S + A - p, 1); break;
          case r_32: done = put(4, S + A, 0); break;
          case r_32s: done = put(4, S + A, 1); break;
          case r_pc64: done = put(8, S + A - p, -1); break;
          case r_gotpcrel:
          case r_gotpcrelx:
          case r_rex_gotpcrelx: done = put(4, got_of(0) + A - p, 1); break;
          case r_gottpoff: done = put(4, got_of(2) + A - p, 1); break;
          case r_tpoff32:
          case r_dtpoff32: done = put(4, tpoff(S) + A, 1); break;
          case r_dtpoff64: done = put(8, tpoff(S) + A, -1); break;
          case r_gotoff64: done = put(8, S + A - got_address, -1); break;
          case r_gotpc32: done = put(4, got_address + A - p, 1); break;
          case r_size32:
          case r_size64: {
            const auto Z = g ? (g->st == state::shared ? g->shared->size
                                : g->st == state::defined ? objects_[g->object].symbols[g->symbol].size
                                : g->st == state::common ? g->common_size : 0)
                             : o.symbols[r.symbol].size;
            done = put(r.type == r_size32 ? 4 : 8, Z + A, r.type == r_size32 ? 0 : -1);
            break;
          }
          case r_tlsgd: {
            // AMD64 psABI §11.2: `data16 lea x@tlsgd(%rip),%rdi; data16 data16 rex.W call __tls_get_addr`
            // becomes `mov %fs:0,%rax; lea x@tpoff(%rax),%rax`.
            static constexpr std::array<std::uint8_t, 4> lea{0x66, 0x48, 0x8d, 0x3d};
            static constexpr std::array<std::uint8_t, 4> call{0x66, 0x66, 0x48, 0xe8};
            if (at < 4 || at + 12 > image.size() || !std::ranges::equal(std::span(image).subspan(at - 4, 4), lea) ||
                !std::ranges::equal(std::span(image).subspan(at + 4, 4), call))
              return std::unexpected(std::format("{}: unsupported TLS general-dynamic code sequence", where()));
            static constexpr std::array<std::uint8_t, 12> le{0x64, 0x48, 0x8b, 0x04, 0x25, 0, 0, 0, 0, 0x48, 0x8d, 0x80};
            std::ranges::copy(le, image.begin() + (at - 4));
            ++ri;
            store(image, at + 8, 4, tpoff(S));
            if (static_cast<std::int64_t>(tpoff(S)) != static_cast<std::int32_t>(tpoff(S)))
              return std::unexpected(std::format("{}: TLS offset overflows", where()));
            break;
          }
          case r_tlsld: {
            // `lea x@tlsld(%rip),%rdi; call __tls_get_addr` becomes `mov %fs:0,%rax` with prefixes.
            static constexpr std::array<std::uint8_t, 3> lea{0x48, 0x8d, 0x3d};
            if (at < 3 || at + 9 > image.size() || !std::ranges::equal(std::span(image).subspan(at - 3, 3), lea) ||
                image[at + 4] != 0xe8)
              return std::unexpected(std::format("{}: unsupported TLS local-dynamic code sequence", where()));
            static constexpr std::array<std::uint8_t, 12> le{0x66, 0x66, 0x66, 0x64, 0x48, 0x8b, 0x04, 0x25, 0, 0, 0, 0};
            std::ranges::copy(le, image.begin() + (at - 3));
            ++ri;
            break;
          }
          default: return std::unexpected(std::format("{}: unsupported x86-64 relocation type {}", where(), r.type));
        }
        if (!done) return std::unexpected(done.error());
      }
    }
  }

  // GOT, PLT and copy relocation addresses.
  {
    for (std::size_t i = 0; i < got_.size(); ++i) {
      const auto slot_address = got_address + got_entry * i;
      store(image, slot_address - base_, 8, got_[i].value);
      if (got_[i].dynsym < 0) continue;
      (shared_ && !got_[i].address ? plt_relocs_ : dyn_relocs_)[got_[i].reloc].address = slot_address;
    }
    std::size_t copy = 0;
    for (const auto id : copies_) {
      for (; copy < dyn_relocs_.size() && dyn_relocs_[copy].type != m_->copy; ++copy) {}
      dyn_relocs_[copy++].address = globals_[id].address;
    }
    for (std::uint32_t pi = 0; pi < plt_.size(); ++pi) {
      const auto stub = outs_[o_plt].address + pi * m_->plt_entry;
      const auto slot = got_address + got_entry * got_index_.at(got_key{0, plt_[pi], 0});
      const auto at = stub - base_;
      if (m_ == &aarch64_machine) {
        // adrp x16, slot; ldr x17, [x16, :lo12:slot]; add x16, x16, :lo12:slot; br x17. x16 and
        // x17 are the intra-procedure-call scratch registers (AAPCS64 §6.1.1).
        const auto pages = static_cast<std::uint32_t>(((slot >> 12) - (stub >> 12)) & 0x1fffff);
        const auto low = static_cast<std::uint32_t>(slot & 0xfff);
        store(image, at, 4, 0x90000010u | (pages & 3) << 29 | (pages >> 2) << 5);
        store(image, at + 4, 4, 0xf9400211u | (low >> 3) << 10);
        store(image, at + 8, 4, 0x91000210u | low << 10);
        store(image, at + 12, 4, 0xd61f0220u);
        continue;
      }
      image[at] = 0xff;  // jmp *slot(%rip)
      image[at + 1] = 0x25;
      store(image, at + 2, 4, slot - (stub + 6));
    }
  }

  if (finalizer_) {
    // adrp x1, slot; ldr x1, [x1, :lo12:slot]; cbz x1, 1f; adrp x0, __dso_handle;
    // add x0, x0, :lo12:__dso_handle; br x1; 1: ret. The slot holds __cxa_finalize, or zero.
    const auto slot = got_address + got_entry * got_index_.at(got_key{0, cxa_finalize_, 0});
    const auto at = finalizer_address_ - base_;
    const auto adrp = [&](std::uint32_t rd, std::uint64_t from, std::uint64_t to) {
      const auto pages = static_cast<std::uint32_t>(((to >> 12) - (from >> 12)) & 0x1fffff);
      return 0x90000000u | rd | (pages & 3) << 29 | (pages >> 2) << 5;
    };
    const std::array<std::uint32_t, finalizer_size / 4> code{
        adrp(1, finalizer_address_, slot), 0xf9400021u | static_cast<std::uint32_t>((slot & 0xfff) >> 3) << 10,
        0xb4000081u, adrp(0, finalizer_address_ + 12, dso_handle),
        0x91000000u | static_cast<std::uint32_t>(dso_handle & 0xfff) << 10, 0xd61f0020u, 0xd65f03c0u};
    for (std::size_t i = 0; i < code.size(); ++i) store(image, at + 4 * i, 4, code[i]);
    store(image, outs_[o_fini_array].address - base_, 8, finalizer_address_);
    relatives_.emplace_back(outs_[o_fini_array].address, finalizer_address_);
  }

  // Exception-frame header and terminator (the unwinder's linear search stops at a zero length).
  if (has_eh_frame) {
    const auto hdr = outs_[o_eh_frame_hdr].address;
    const auto eh = outs_[o_eh_frame].address;
    std::vector<std::pair<std::int64_t, std::int64_t>> table;
    bool searchable = true;
    for (const auto& [oi, si] : outs_[o_eh_frame].inputs) {
      const auto& s = objects_[oi].sections[si];
      const auto base = s.address - base_;
      const auto contents = std::span(image).subspan(base, s.size);
      for (std::size_t at = 0; at + 8 <= contents.size(); at += 4 + load<std::uint32_t>(contents, at)) {
        const auto id = load<std::uint32_t>(contents, at + 4);
        if (id == 0) continue;
        const auto cie_at = at + 4 - id;
        const auto cie = contents.subspan(cie_at, 4 + load<std::uint32_t>(contents, cie_at));
        const auto encoding = fde_encoding(cie);
        std::int64_t pc = 0;
        if (encoding == 0x1b) pc = static_cast<std::int64_t>(s.address + at + 8) + static_cast<std::int32_t>(load<std::uint32_t>(contents, at + 8));
        else if (encoding == 0x03) pc = load<std::uint32_t>(contents, at + 8);
        else if (encoding == 0x00) pc = static_cast<std::int64_t>(load<std::uint64_t>(contents, at + 8));
        else searchable = false;
        table.emplace_back(pc - static_cast<std::int64_t>(hdr), static_cast<std::int64_t>(s.address + at) - static_cast<std::int64_t>(hdr));
      }
    }
    std::ranges::sort(table);
    const auto at = hdr - base_;
    image[at] = 1;                             // version
    image[at + 1] = 0x1b;                      // eh_frame_ptr: DW_EH_PE_pcrel | sdata4
    image[at + 2] = searchable ? 0x03 : 0xff;  // fde_count: udata4, or omitted
    image[at + 3] = searchable ? 0x3b : 0xff;  // table: DW_EH_PE_datarel | sdata4, or omitted
    store(image, at + 4, 4, eh - (hdr + 4));
    store(image, at + 8, 4, searchable ? table.size() : 0);
    if (searchable) {
      for (std::size_t i = 0; i < table.size(); ++i) {
        store(image, at + 12 + 8 * i, 4, static_cast<std::uint64_t>(table[i].first));
        store(image, at + 16 + 8 * i, 4, static_cast<std::uint64_t>(table[i].second));
      }
    }
  }

  // .interp
  if (!shared_) std::ranges::copy(opts_.interpreter, image.begin() + (outs_[o_interp].address - base_));
  // .dynstr
  std::ranges::copy(dynstr, image.begin() + (outs_[o_dynstr].address - base_));
  // .dynsym
  const auto shndx_of = [&](std::uint64_t addr, bool tls) -> std::uint16_t {
    std::uint16_t index = 1;
    for (const auto& out : outs_) {
      if (out.size == 0) continue;
      // .tbss shares its addresses with the RW sections after it.
      if (addr >= out.address && addr < out.address + out.size && tls == ((out.flags & shf_tls) != 0)) return index;
      ++index;
    }
    return static_cast<std::uint16_t>(shn_abs);
  };
  bool unique_symbols = false;
  for (std::size_t i = 0; i < dynsyms_.size(); ++i) {
    const auto& g = globals_[dynsyms_[i]];
    const auto at = outs_[o_dynsym].address - base_ + (i + 1) * sym_size;
    store(image, at, 4, dynstr_index.at(g.name));
    const bool weak = g.copy                                                   ? false
                      : g.st == state::shared || g.st == state::undefined ? !g.strong_reference
                                                                          : g.weak_definition;
    std::uint8_t type = stt_notype;
    if (g.st == state::shared) type = g.shared->type == stt_gnu_ifunc ? stt_func : g.shared->type;
    else if (g.st == state::defined) type = objects_[g.object].symbols[g.symbol].type;
    else if (g.st == state::common) type = stt_object;
    // One definition of a C++ inline variable or static member serves the process (STB_GNU_UNIQUE).
    const bool unique = g.st == state::defined && objects_[g.object].symbols[g.symbol].bind == stb_gnu_unique;
    unique_symbols |= unique;
    image[at + 4] = static_cast<std::uint8_t>(((unique ? stb_gnu_unique : weak ? stb_weak : stb_global) << 4) | type);
    const bool defined_here = g.copy || g.st == state::defined || g.st == state::common;
    image[at + 5] = defined_here && g.visibility == stv_protected ? stv_protected : stv_default;
    const bool absolute = g.st == state::defined && objects_[g.object].symbols[g.symbol].shndx == sym_abs;
    store(image, at + 6, 2, absolute ? shn_abs : defined_here ? shndx_of(g.address, type == stt_tls) : 0);
    store(image, at + 8, 8, defined_here ? g.address : 0);
    const auto size = g.st == state::shared   ? g.shared->size
                      : g.st == state::defined ? objects_[g.object].symbols[g.symbol].size
                      : g.st == state::common  ? g.common_size
                                               : 0;
    store(image, at + 16, 8, size);
  }
  // .hash
  {
    const auto at = outs_[o_hash].address - base_;
    store(image, at, 4, buckets);
    store(image, at + 4, 4, symbol_count);
    std::vector<std::uint32_t> bucket(buckets), chain(symbol_count);
    for (std::size_t i = 1; i < symbol_count; ++i) {
      const auto h = elf_hash(globals_[dynsyms_[i - 1]].name) % buckets;
      chain[i] = bucket[h];
      bucket[h] = static_cast<std::uint32_t>(i);
    }
    for (std::size_t i = 0; i < buckets; ++i) store(image, at + 8 + 4 * i, 4, bucket[i]);
    for (std::size_t i = 0; i < symbol_count; ++i) store(image, at + 8 + 4 * (buckets + i), 4, chain[i]);
  }
  // .gnu.version and .gnu.version_r
  if (!verneed.empty()) {
    const auto vs = outs_[o_versym].address - base_;
    for (std::size_t i = 0; i < versym.size(); ++i) store(image, vs + 2 * i, 2, versym[i]);
    auto at = outs_[o_verneed].address - base_;
    for (std::size_t n = 0; n < verneed.size(); ++n) {
      const auto& need = verneed[n];
      const auto count = need.versions.size();
      store(image, at, 2, 1);
      store(image, at + 2, 2, count);
      store(image, at + 4, 4, dynstr_index.at(libraries_[need.library].library.soname));
      store(image, at + 8, 4, 16);
      store(image, at + 12, 4, n + 1 < verneed.size() ? 16 + 16 * count : 0);
      at += 16;
      for (std::size_t v = 0; v < count; ++v) {
        store(image, at, 4, elf_hash(need.versions[v].first));
        store(image, at + 4, 2, 0);
        store(image, at + 6, 2, need.versions[v].second);
        store(image, at + 8, 4, dynstr_index.at(need.versions[v].first));
        store(image, at + 12, 4, v + 1 < count ? 16 : 0);
        at += 16;
      }
    }
  }
  // .rela.dyn: a shared object's RELATIVE relocations first, then those of symbols; .rela.plt.
  if (relatives_.size() != relative_count_) return std::unexpected("lost RELATIVE relocation");
  for (std::size_t i = 0; i < relatives_.size(); ++i) {
    const auto at = outs_[o_rela_dyn].address - base_ + i * rela_size;
    store(image, at, 8, relatives_[i].first);
    store(image, at + 8, 8, m_->relative);
    store(image, at + 16, 8, relatives_[i].second);
  }
  for (auto [table, relocs, first] : {std::tuple{o_rela_dyn, &dyn_relocs_, relatives_.size()},
                                      std::tuple{o_rela_plt, &plt_relocs_, std::size_t{0}}}) {
    for (std::size_t i = 0; i < relocs->size(); ++i) {
      const auto at = outs_[table].address - base_ + (first + i) * rela_size;
      const auto& d = (*relocs)[i];
      store(image, at, 8, d.address);
      store(image, at + 8, 8, (std::uint64_t{d.dynsym} << 32) | d.type);
      store(image, at + 16, 8, static_cast<std::uint64_t>(d.addend));
    }
  }
  // .dynamic
  {
    auto at = outs_[o_dynamic].address - base_;
    const auto tag = [&](std::uint64_t t, std::uint64_t v) {
      store(image, at, 8, t);
      store(image, at + 8, 8, v);
      at += dyn_size;
    };
    for (const auto& n : needed) tag(dt_needed, n.name);
    if (has_init) tag(dt_init, globals_[names_.at("_init")].address);
    if (has_fini) tag(dt_fini, globals_[names_.at("_fini")].address);
    if (has_array(o_preinit_array)) {
      tag(dt_preinit_array, outs_[o_preinit_array].address);
      tag(dt_preinit_arraysz, outs_[o_preinit_array].size);
    }
    if (has_array(o_init_array)) {
      tag(dt_init_array, outs_[o_init_array].address);
      tag(dt_init_arraysz, outs_[o_init_array].size);
    }
    if (has_array(o_fini_array)) {
      tag(dt_fini_array, outs_[o_fini_array].address);
      tag(dt_fini_arraysz, outs_[o_fini_array].size);
    }
    tag(dt_hash, outs_[o_hash].address);
    tag(dt_strtab, outs_[o_dynstr].address);
    tag(dt_symtab, outs_[o_dynsym].address);
    tag(dt_strsz, dynstr.size());
    tag(dt_syment, sym_size);
    if (shared_) tag(dt_soname, soname);
    else tag(dt_debug, 0);
    tag(dt_rela, outs_[o_rela_dyn].address);
    tag(dt_relasz, outs_[o_rela_dyn].size);
    tag(dt_relaent, rela_size);
    if (!plt_relocs_.empty()) {
      tag(dt_pltgot, got_address);
      tag(dt_pltrelsz, outs_[o_rela_plt].size);
      tag(dt_pltrel, dt_rela);
      tag(dt_jmprel, outs_[o_rela_plt].address);
    }
    tag(dt_flags, df_bind_now);
    tag(dt_flags_1, df_1_now);
    if (!verneed.empty()) {
      tag(dt_versym, outs_[o_versym].address);
      tag(dt_verneed, outs_[o_verneed].address);
      tag(dt_verneednum, verneed.size());
    }
    tag(dt_null, 0);
  }

  // -- Section headers, for inspection tools; the loader uses only program headers.
  bytes shstrtab{0};
  bytes section_headers(shdr_size);  // the null section
  const auto add_header = [&](std::string_view name, std::uint32_t type, std::uint64_t flags, std::uint64_t addr,
                              std::uint64_t offset, std::uint64_t size, std::uint32_t link, std::uint32_t info,
                              std::uint64_t align, std::uint64_t entsize) {
    const auto name_at = shstrtab.size();
    shstrtab.insert(shstrtab.end(), name.begin(), name.end());
    shstrtab.push_back(0);
    append(section_headers, static_cast<std::uint32_t>(name_at));
    append(section_headers, type);
    append(section_headers, flags);
    append(section_headers, addr);
    append(section_headers, offset);
    append(section_headers, size);
    append(section_headers, link);
    append(section_headers, info);
    append(section_headers, align);
    append(section_headers, entsize);
  };
  std::array<std::uint32_t, o_count> header_index{};
  {
    std::uint32_t next = 1;
    for (std::uint8_t k = 0; k < o_count; ++k)
      if (outs_[k].size != 0) header_index[k] = next++;
  }
  for (std::uint8_t k = 0; k < o_count; ++k) {
    const auto& out = outs_[k];
    if (out.size == 0) continue;
    std::uint32_t link = 0, info = 0;
    if (k == o_hash || k == o_rela_dyn || k == o_rela_plt || k == o_versym) link = header_index[o_dynsym];
    if (k == o_dynsym) {
      link = header_index[o_dynstr];
      info = 1;
    }
    if (k == o_dynamic) link = header_index[o_dynstr];
    if (k == o_verneed) {
      link = header_index[o_dynstr];
      info = static_cast<std::uint32_t>(verneed.size());
    }
    add_header(out.name, out.type, out.flags, out.address, out.address - base_, out.size, link, info, out.align,
               out.entsize);
  }
  const auto shstrndx = static_cast<std::uint16_t>(section_headers.size() / shdr_size);
  add_header(".shstrtab", sht_strtab, 0, 0, image.size(), 0, 0, 0, 1, 0);
  store(section_headers, section_headers.size() - shdr_size + 32, 8, shstrtab.size());
  const auto shstrtab_offset = image.size();
  image.insert(image.end(), shstrtab.begin(), shstrtab.end());
  image.resize(align_up(image.size(), 8));
  const auto shoff = image.size();
  store(section_headers, section_headers.size() - shdr_size + 24, 8, shstrtab_offset);
  image.insert(image.end(), section_headers.begin(), section_headers.end());

  // -- ELF and program headers.
  const auto start = names_.find("_start");
  if (!shared_ && (start == names_.end() || globals_[start->second].st != state::defined))
    return std::unexpected("hosted ELF entry symbol '_start' is undefined");
  // STB_GNU_UNIQUE is a GNU extension of the gABI: the object says so with ELFOSABI_GNU.
  constexpr std::uint8_t elfosabi_none = 0, elfosabi_gnu = 3;
  bytes header{0x7f, 'E', 'L', 'F', 2, 1, 1, unique_symbols ? elfosabi_gnu : elfosabi_none};
  header.resize(16);
  append(header, static_cast<std::uint16_t>(shared_ ? 3 : 2));  // ET_DYN or ET_EXEC
  append(header, m_->number);
  append(header, std::uint32_t{1});
  append(header, shared_ ? std::uint64_t{0} : globals_[start->second].address);
  append(header, ehdr_size);
  append(header, static_cast<std::uint64_t>(shoff));
  append(header, std::uint32_t{0});
  append(header, static_cast<std::uint16_t>(ehdr_size));
  append(header, static_cast<std::uint16_t>(phdr_size));
  append(header, phnum);
  append(header, static_cast<std::uint16_t>(shdr_size));
  append(header, static_cast<std::uint16_t>(section_headers.size() / shdr_size));
  append(header, shstrndx);
  const auto phdr = [&](std::uint32_t type, std::uint32_t flags, std::uint64_t addr, std::uint64_t filesz,
                        std::uint64_t memsz, std::uint64_t align) {
    append(header, type);
    append(header, flags);
    append(header, addr - base_);
    append(header, addr);
    append(header, addr);
    append(header, filesz);
    append(header, memsz);
    append(header, align);
  };
  if (!shared_) {
    phdr(pt_phdr, pf_r, base_ + ehdr_size, phnum * phdr_size, phnum * phdr_size, 8);
    phdr(pt_interp, pf_r, outs_[o_interp].address, outs_[o_interp].size, outs_[o_interp].size, 1);
  }
  phdr(pt_load, pf_r, base_, segment_file_end[0] - base_, segment_end[0] - base_, m_->page_size);
  phdr(pt_load, pf_r | pf_x, segment_start[1], segment_file_end[1] - segment_start[1],
       segment_end[1] - segment_start[1], m_->page_size);
  phdr(pt_load, pf_r | pf_w, segment_start[2], segment_file_end[2] - segment_start[2],
       segment_end[2] - segment_start[2], m_->page_size);
  phdr(pt_dynamic, pf_r | pf_w, outs_[o_dynamic].address, outs_[o_dynamic].size, outs_[o_dynamic].size, 8);
  if (has_tls)
    phdr(pt_tls, pf_r, tls_start_, outs_[o_tdata].size, tls_size_, tls_align_);
  if (has_eh_frame)
    phdr(pt_gnu_eh_frame, pf_r, outs_[o_eh_frame_hdr].address, outs_[o_eh_frame_hdr].size, outs_[o_eh_frame_hdr].size, 4);
  {
    append(header, pt_gnu_stack);
    append(header, pf_r | pf_w);
    for (int i = 0; i < 5; ++i) append(header, std::uint64_t{0});
    append(header, std::uint64_t{16});
  }
  std::ranges::copy(header, image.begin());
  return image;
}

}  // namespace

std::expected<std::vector<std::uint8_t>, std::string> link(std::span<const input> inputs, const options& opts) {
  if (const abi_manifest* manifest = abi_manifest_for(opts.manifest);
      !opts.soname && opts.interpreter.empty() && manifest && !manifest->interpreter.empty()) {
    options effective = opts;
    effective.interpreter = std::string(manifest->interpreter);
    return linker(inputs, effective).run();
  }
  return linker(inputs, opts).run();
}

std::optional<input_kind> classify(std::string_view bytes) {
  if (bytes.starts_with("!<arch>\n")) return input_kind::archive;
  if (bytes.size() >= 18 && bytes.starts_with("\x7f" "ELF")) {
    const auto type = static_cast<unsigned char>(bytes[16]) | static_cast<unsigned char>(bytes[17]) << 8;
    if (type == 1) return input_kind::object;
    if (type == 3) return input_kind::shared;
  }
  return std::nullopt;
}

std::expected<std::vector<script_input>, std::string> read_script(std::string_view text) {
  std::vector<std::string_view> tokens;
  for (std::size_t at = 0; at < text.size();) {
    const char c = text[at];
    if (text.substr(at).starts_with("/*")) {
      const auto end = text.find("*/", at + 2);
      if (end == std::string_view::npos) return std::unexpected("unterminated comment in linker script");
      at = end + 2;
    } else if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',') {
      ++at;
    } else if (c == '(' || c == ')') {
      tokens.push_back(text.substr(at, 1));
      ++at;
    } else {
      const auto end = text.find_first_of(" \t\r\n(),", at);
      tokens.push_back(text.substr(at, end == std::string_view::npos ? std::string_view::npos : end - at));
      at = end == std::string_view::npos ? text.size() : end;
    }
  }
  std::vector<script_input> result;
  for (std::size_t i = 0; i < tokens.size();) {
    const auto command = tokens[i];
    if (i + 1 >= tokens.size() || tokens[i + 1] != "(")
      return std::unexpected(std::format("unsupported linker script command '{}'", command));
    i += 2;
    const bool inputs = command == "GROUP" || command == "INPUT";
    if (!inputs && command != "OUTPUT_FORMAT")
      return std::unexpected(std::format("unsupported linker script command '{}'", command));
    bool as_needed = false;
    for (; i < tokens.size(); ++i) {
      if (tokens[i] == ")") {
        if (!as_needed) break;
        as_needed = false;  // the end of AS_NEEDED ( ... )
        continue;
      }
      if (!inputs) continue;
      if (tokens[i] == "AS_NEEDED") {
        if (as_needed || i + 1 >= tokens.size() || tokens[i + 1] != "(")
          return std::unexpected("invalid AS_NEEDED in linker script");
        as_needed = true;
        ++i;
        continue;
      }
      if (!tokens[i].starts_with('/'))
        return std::unexpected(std::format("unsupported linker script input '{}'", tokens[i]));
      result.push_back({std::string(tokens[i]), as_needed});
    }
    if (i >= tokens.size()) return std::unexpected("unterminated linker script command");
    ++i;
  }
  return result;
}

}  // namespace ycxx::link::elf::hosted
