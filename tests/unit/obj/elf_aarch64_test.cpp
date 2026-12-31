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
