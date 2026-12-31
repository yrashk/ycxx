// AArch64 ELF relocatable objects: the relocation types of aaelf64 §5.7 that each abstract kind
// becomes, chosen by the instruction under it, and the reader's inverse. The instruction words
// are hand-encoded from the Arm ARM.
import std;
import ycxx.obj.elf;
import ycxx.unit;

using ycxx::unit::check;
namespace obj = ycxx::obj;
using obj::reloc_kind;

namespace {

std::uint64_t field(std::span<const std::uint8_t> bytes, std::size_t offset, std::size_t width) {
  std::uint64_t value = 0;
  for (std::size_t i = 0; i < width; ++i) value |= std::uint64_t{bytes[offset + i]} << (8 * i);
  return value;
}

// One instruction per relocation, and the type each must take.
struct Site {
  std::uint32_t word;
  reloc_kind kind;
  std::uint32_t type;
  std::string_view what;
};
constexpr std::array sites{
    Site{0x94000000, reloc_kind::branch26, 283, "BL: CALL26"},
    Site{0x14000000, reloc_kind::branch26, 282, "B: JUMP26"},
    Site{0x90000000, reloc_kind::page21, 275, "ADRP: ADR_PREL_PG_HI21"},
    Site{0x91000000, reloc_kind::pageoff12, 277, "ADD: ADD_ABS_LO12_NC"},
    Site{0x39400000, reloc_kind::pageoff12, 278, "LDRB: LDST8_ABS_LO12_NC"},
    Site{0x79400000, reloc_kind::pageoff12, 284, "LDRH: LDST16_ABS_LO12_NC"},
    Site{0xb9400000, reloc_kind::pageoff12, 285, "LDR W: LDST32_ABS_LO12_NC"},
    Site{0xf9000000, reloc_kind::pageoff12, 286, "STR X: LDST64_ABS_LO12_NC"},
    Site{0xfd400000, reloc_kind::pageoff12, 286, "LDR D: LDST64_ABS_LO12_NC"},
    Site{0x3dc00000, reloc_kind::pageoff12, 299, "LDR Q: LDST128_ABS_LO12_NC"},
    Site{0x90000000, reloc_kind::got_page21, 311, "ADRP: ADR_GOT_PAGE"},
    Site{0xf9400000, reloc_kind::got_pageoff12, 312, "LDR X: LD64_GOT_LO12_NC"},
};

obj::object fixture() {
  obj::object o;
  o.name = "aarch64-fixture.o";
  o.arch = obj::target::aarch64_linux;
  const auto text = o.add_section(obj::standard_section::text);
  const auto data = o.add_section(obj::standard_section::data);
  o.define("start", obj::binding::global, text);
  const auto external = o.reference("external");
  const auto local = o.define("local_data", obj::binding::local, data);
  for (const Site& s : sites) {
    o.sections[text].emit32(s.word);
    o.sections[text].relocate(s.kind, s.kind == reloc_kind::branch26 || s.kind == reloc_kind::got_page21 ||
                                              s.kind == reloc_kind::got_pageoff12 ? external : local,
                              s.kind == reloc_kind::page21 ? 16 : 0);
  }
  auto& d = o.sections[data];
  d.align(3);
  d.emit64(0);
  d.relocate(reloc_kind::abs64, external, 8);
  d.emit32(0);
  d.relocate(reloc_kind::abs32, local);
  d.emit32(0);
  d.relocate(reloc_kind::prel32, external, -4);
  d.emit64(0);
  d.relocate(reloc_kind::prel64, local, 2);
  return o;
}

// The section header field `at` of section `index`.
std::uint64_t shdr(std::span<const std::uint8_t> file, std::size_t index, std::size_t at, std::size_t width) {
  return field(file, field(file, 40, 8) + index * 64 + at, width);
}

void set_field(std::span<std::uint8_t> file, std::size_t offset, std::size_t width, std::uint64_t value) {
  for (std::size_t i = 0; i < width; ++i) file[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

using Bytes = std::vector<std::uint8_t>;

// BuildAttr64 2026Q3 uses a length that includes the word itself and the NUL in the name.
void add_subsection(Bytes& attributes, std::string_view name, std::uint8_t optional, std::uint8_t encoding,
                    std::initializer_list<std::uint8_t> entries) {
  const auto start = attributes.size();
  attributes.resize(start + 4);
  attributes.insert(attributes.end(), name.begin(), name.end());
  attributes.insert(attributes.end(), {0, optional, encoding});
  attributes.insert(attributes.end(), entries);
  set_field(attributes, start, 4, attributes.size() - start);
}

// Replace a section while keeping the writer's other offsets valid.
void replace_section(Bytes& file, std::size_t index, std::string_view name, std::uint32_t type,
                     std::span<const std::uint8_t> contents) {
  const auto shoff = field(file, 40, 8);
  const auto shstr = field(file, 62, 2);
  const auto names_offset = shdr(file, shstr, 24, 8);
  const auto names_size = shdr(file, shstr, 32, 8);
  Bytes names(file.begin() + names_offset, file.begin() + names_offset + names_size);
  names.insert(names.end(), name.begin(), name.end());
  names.push_back(0);
  const auto section_offset = file.size();
  file.insert(file.end(), contents.begin(), contents.end());
  set_field(file, shoff + shstr * 64 + 24, 8, file.size());
  set_field(file, shoff + shstr * 64 + 32, 8, names.size());
  file.insert(file.end(), names.begin(), names.end());
  const auto section = shoff + index * 64;
  set_field(file, section, 4, names_size);
  set_field(file, section + 4, 4, type);
  set_field(file, section + 8, 8, 0);
  set_field(file, section + 24, 8, section_offset);
  set_field(file, section + 32, 8, contents.size());
  set_field(file, section + 40, 8, 0);
  set_field(file, section + 48, 8, 1);
  set_field(file, section + 56, 8, 0);
}

void read_build_attributes() {
  constexpr std::string_view features = "aeabi_feature_and_bits";
  constexpr std::string_view attrs_name = ".ARM.attributes";
  constexpr std::uint32_t attrs_type = 0x70000003;
  constexpr std::uint32_t relocation_index = 3, attrs_index = 4, symtab_index = 5;
  obj::object o;
  o.arch = obj::target::aarch64_linux;
  const auto text = o.add_section(obj::standard_section::text);
  const auto data = o.add_section(obj::standard_section::data);
  o.define("local_placeholder", obj::binding::local, text);
  const auto entry = o.define("entry", obj::binding::global, text);
  o.sections[text].emit32(0xd65f03c0);  // RET
  o.sections[data].emit64(0);
  o.sections[data].relocate(reloc_kind::abs64, entry);
  const auto written = obj::elf::write_object(o);
  if (!written) return check(false, written.error());

  auto fixture = [&](std::span<const std::uint8_t> attributes) {
    auto file = *written;
    replace_section(file, attrs_index, attrs_name, attrs_type, attributes);
    const auto local = shdr(file, symtab_index, 24, 8) + 24;
    set_field(file, local, 4, 0);
    set_field(file, local + 4, 1, 3);  // STB_LOCAL, STT_SECTION
    set_field(file, local + 6, 2, attrs_index);
    return file;
  };
  auto accepts = [&](std::span<const std::uint8_t> attributes, std::string_view description) {
    const auto result = obj::elf::read_object(fixture(attributes), "build-attributes.o");
    check(result && result->sections.size() == 2 && result->symbols.size() == 1 &&
              result->symbols.front().name_view() == "entry" && result->sections[1].relocs.size() == 1,
          result ? description : result.error());
  };
  auto rejects = [](std::span<const std::uint8_t> file, std::string_view reason) {
    const auto result = obj::elf::read_object(file, "build-attributes.o");
    check(!result && result.error().contains(reason), reason);
  };

  Bytes zero_features{'A'};
  add_subsection(zero_features, features, 1, 0, {2, 0, 0, 0, 0x80, 0, 0x80, 0, 1, 0});
  accepts(zero_features, "zero features, reordered tags and an equivalent padded duplicate");
  const Bytes omitted{'A'};
  accepts(omitted, "an empty attributes section leaves public features omitted");
  Bytes optional{'A'};
  add_subsection(optional, features, 1, 0, {2, 0, 31, 0});
  add_subsection(optional, "anon_strings", 1, 1, {1, 'x', 0, 1, 'x', 0, 2, 0});
  add_subsection(optional, "anon_wide", 1, 0, {2, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 1});
  accepts(optional, "omitted and unknown zero feature tags, and optional private NTBS and wide ULEB128");

  rejects(fixture(Bytes{'B'}), "format version");
  rejects(fixture(Bytes{'A', 1}), "truncated AArch64 build attributes subsection length");
  rejects(fixture(Bytes{'A', 20, 0, 0, 0, 'a', 0, 1, 0}), "invalid AArch64 build attributes subsection length");
  rejects(fixture(Bytes{'A', 8, 0, 0, 0, 'a', 'b', 'c', 'd'}), "subsection name or header");
  auto invalid_subsection = [&](std::string_view name, std::uint8_t optional, std::uint8_t encoding,
                                std::initializer_list<std::uint8_t> entries, std::string_view reason) {
    Bytes attributes{'A'};
    add_subsection(attributes, name, optional, encoding, entries);
    rejects(fixture(attributes), reason);
  };
  invalid_subsection(features, 1, 0, {0, 1}, "unsupported AArch64 build feature assertion");
  invalid_subsection(features, 1, 0, {31, 2}, "unsupported AArch64 build feature assertion");
  invalid_subsection(features, 1, 0, {31, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 1},
                     "unsupported AArch64 build feature assertion");
  invalid_subsection(features, 1, 0, {2, 2}, "invalid AArch64 build feature value");
  invalid_subsection(features, 1, 0, {1, 0, 1, 1}, "conflicting AArch64 build attributes values");
  invalid_subsection(features, 0, 0, {}, "invalid AArch64 build attributes comprehension or encoding");
  invalid_subsection(features, 1, 1, {}, "invalid AArch64 build attributes comprehension or encoding");
  invalid_subsection("aeabi_pauthabi", 1, 0, {}, "invalid AArch64 build attributes comprehension or encoding");
  invalid_subsection("aeabi_pauthabi", 0, 0, {1, 1, 2, 1}, "unsupported mandatory AArch64 build attributes");
  invalid_subsection("anon_new", 0, 0, {}, "unsupported mandatory AArch64 build attributes");
  invalid_subsection("anon_new", 2, 0, {}, "invalid AArch64 build attributes comprehension or encoding");
  invalid_subsection("anon_new", 1, 2, {}, "invalid AArch64 build attributes comprehension or encoding");
  invalid_subsection("anon_new", 1, 0, {0x80}, "incomplete AArch64 build attributes tag");
  invalid_subsection("anon_new", 1, 0, {2, 0x80}, "incomplete AArch64 build attributes integer value");
  invalid_subsection("anon_new", 1, 1, {2, 'x'}, "incomplete AArch64 build attributes string value");
  invalid_subsection("anon_new", 1, 1, {1, 'x', 0, 1, 'y', 0}, "conflicting AArch64 build attributes values");

  auto repeated = zero_features;
  add_subsection(repeated, features, 1, 0, {});
  rejects(fixture(repeated), "duplicate AArch64 build attributes subsection name");
  auto file = fixture(zero_features);
  replace_section(file, data + 1, attrs_name, attrs_type, omitted);
  rejects(file, "multiple AArch64 build attributes sections");
  file = fixture(zero_features);
  const auto shoff = field(file, 40, 8);
  const auto attrs_header = shoff + attrs_index * 64;
  set_field(file, attrs_header + 48, 8, 2);
  rejects(file, "invalid AArch64 build attributes section header");
  file = fixture(zero_features);
  set_field(file, attrs_header + 4, 4, 1);
  rejects(file, "unexpected machine, name or type");
  file = fixture(zero_features);
  set_field(file, attrs_header, 4, 0);
  rejects(file, "unexpected machine, name or type");
  file = fixture(zero_features);
  set_field(file, 18, 2, 62);  // EM_X86_64
  rejects(file, "unexpected machine, name or type");
  file = fixture(zero_features);
  const auto local = shdr(file, symtab_index, 24, 8) + 24;
  set_field(file, local + 4, 1, 0);  // an ordinary local symbol into discarded metadata
  rejects(file, "unsupported section index");
  file = fixture(zero_features);
  set_field(file, local + 8, 8, 1);  // a section symbol must have zero value
  rejects(file, "invalid ELF section symbol");
  file = fixture(zero_features);
  set_field(file, shdr(file, relocation_index, 24, 8) + 12, 4, 1);
  rejects(file, "invalid ELF relocation symbol");
  file = fixture(zero_features);
  set_field(file, shoff + relocation_index * 64 + 44, 4, attrs_index);
  rejects(file, "invalid ELF relocation section");
  file = fixture(zero_features);
  replace_section(file, data + 1, ".note.gnu.property", 7, {});
  rejects(file, "unsupported AArch64 ELF GNU property section");
}

void written(std::span<const std::uint8_t> file) {
  check(field(file, 16, 2) == 1 && field(file, 18, 2) == 183, "ET_REL for EM_AARCH64");
  // Sections: null, .text, .data, .rela.text, .rela.data, .note.GNU-stack, .symtab, .strtab, .shstrtab.
  check(field(file, 60, 2) == 9, "nine sections");
  const auto rela_text = shdr(file, 3, 24, 8);
  check(shdr(file, 3, 4, 4) == 4 && shdr(file, 3, 32, 8) == sites.size() * 24 && shdr(file, 3, 44, 4) == 1,
        ".rela.text has a relocation per instruction");
  for (std::size_t i = 0; i < sites.size(); ++i)
    check(field(file, rela_text + 24 * i, 8) == 4 * i && field(file, rela_text + 24 * i + 8, 4) == sites[i].type,
          sites[i].what);
  const auto rela_data = shdr(file, 4, 24, 8);
  constexpr std::array data_types{257u, 258u, 261u, 260u};  // ABS64, ABS32, PREL32, PREL64
  constexpr std::array data_addends{8, 0, -4, 2};
  for (std::size_t i = 0; i < data_types.size(); ++i)
    check(field(file, rela_data + 24 * i + 8, 4) == data_types[i] &&
              static_cast<std::int64_t>(field(file, rela_data + 24 * i + 16, 8)) == data_addends[i],
          "data relocations: ABS64, ABS32, PREL32 and PREL64 with their addends");
}

void rejects(std::string_view reason, const obj::object& o) {
  const auto result = obj::elf::write_object(o);
  check(!result && result.error().contains(reason), reason);
}

// A relocation type that does not fit its instruction is refused on input.
void read_mismatch(std::vector<std::uint8_t> file) {
  const auto rela_text = shdr(file, 3, 24, 8);
  file[rela_text + 8] = 278 & 0xff;  // the ADD's first relocation, made an LDST8
  file[rela_text + 9] = 278 >> 8;
  file[rela_text] = 12;  // at the ADD (site 3)
  const auto read = obj::elf::read_object(file, "mismatch.o");
  check(!read && read.error().contains("on an instruction of another kind"), "LDST8 on an ADD is refused");
}

void read_comment_mappings() {
  obj::object o;
  o.arch = obj::target::aarch64_linux;
  const auto data = o.add_section(obj::standard_section::data);
  const auto comment = o.add_section(obj::standard_section::data_const);
  o.sections[data].emit64(0);
  o.sections[comment].emit("producer");
  o.define("$d.allocated", obj::binding::local, data, 0);
  o.define("$d", obj::binding::local, comment, 0);
  o.define("$d.producer", obj::binding::local, comment, 4);
  const auto exported = o.define("exported", obj::binding::global, data, 0);
  o.sections[data].relocate(reloc_kind::abs64, exported);
  auto file = obj::elf::write_object(o);
  check(file.has_value(), "write input for discarded AArch64 mapping metadata");
  if (!file) return;

  // Convert the second PROGBITS section into ordinary non-allocated producer metadata.
  const auto shoff = field(*file, 40, 8);
  const auto shstrtab = field(*file, 62, 2);
  const auto comment_name = shdr(*file, shstrtab, 24, 8) + shdr(*file, 2, 0, 4);
  std::ranges::copy(std::string_view(".comment\0", 9), file->begin() + comment_name);
  std::fill_n(file->begin() + shoff + 2 * 64 + 8, 8, 0);  // sh_flags

  const auto read = obj::elf::read_object(*file, "comment.o");
  check(read && read->sections.size() == 1 && read->symbols.size() == 2 &&
            read->symbols.front().name_view() == "$d.allocated",
        "drop short and long comment mappings but retain an allocated mapping");

  const auto symtab = shdr(*file, 5, 24, 8);
  const auto strtab = shdr(*file, 6, 24, 8);
  const auto short_mapping = symtab + 2 * 24;
  const auto long_mapping = symtab + 3 * 24;
  const auto rela = shdr(*file, 3, 24, 8);
  const auto reject = [&](std::size_t at, std::uint8_t byte, std::string_view reason) {
    auto bad = *file;
    bad[at] = byte;
    const auto rejected = obj::elf::read_object(bad, "comment.o");
    check(!rejected && rejected.error().contains(reason), reason);
  };
  reject(strtab + field(*file, short_mapping, 4) + 1, 'x', "unsupported section index");
  reject(strtab + field(*file, long_mapping, 4) + 2, '_', "unsupported section index");
  reject(short_mapping, 0, "unsupported section index");  // st_name is a single-byte offset in this fixture.
  reject(short_mapping + 8, static_cast<std::uint8_t>(o.sections[comment].size()), "out-of-section value or size");
  reject(short_mapping + 16, 1, "unsupported type, size, binding or visibility");
  reject(rela + 12, 2, "invalid ELF relocation symbol");
}

}  // namespace

int main() {
  read_build_attributes();
  const auto o = fixture();
  const auto file = obj::elf::write_object(o);
  check(file.has_value(), file ? "valid AArch64 ELF fixture" : file.error());
  if (file) {
    written(*file);
    const auto read = obj::elf::read_object(*file, o.name);
    check(read.has_value(), read ? "read the AArch64 fixture back" : read.error());
    if (read) {
      check(read->arch == obj::target::aarch64_linux, "the machine sets the object's target");
      check(read->sections[0].bytes == o.sections[0].bytes && read->sections[1].bytes == o.sections[1].bytes,
            "section contents survive");
      const auto kinds = [](const obj::object& x, std::size_t s) {
        std::vector<std::pair<std::uint32_t, reloc_kind>> out;
        for (const auto& r : x.sections[s].relocs) out.emplace_back(r.offset, r.kind);
        return out;
      };
      check(kinds(*read, 0) == kinds(o, 0) && kinds(*read, 1) == kinds(o, 1), "relocation kinds survive");
    }
    read_mismatch(*file);
  }
  read_comment_mappings();

  auto bad = o;
  bad.sections[0].bytes[0] = 0;  // the BL becomes a word that is not a branch
  bad.sections[0].bytes[3] = 0;
  rejects("AArch64 relocation on an unexpected instruction", bad);
  bad = o;
  bad.sections[0].relocs[0].kind = reloc_kind::x86_64_pc32;
  rejects("unsupported AArch64 relocation", bad);
  bad = o;
  bad.sections.push_back(obj::section::standard(obj::standard_section::gcc_except_table));
  rejects("invalid ELF handler table or frame section", bad);  // an LSDA without frames (#1991)
  return ycxx::unit::result("unit.elf_aarch64");
}
