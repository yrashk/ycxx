// A static AArch64 Linux executable linked from two objects whose instructions are hand-encoded
// from the Arm ARM; the relocations are aaelf64's. Each patched field is decoded and checked
// against the addresses the program headers give the symbols. A GOT access of a definition is
// relaxed to its address (#2022); an undefined weak name's keeps a slot. A dynamic link calls a
// shared object's function through a thunk and a GLOB_DAT slot (#1991).
import std;
import ycxx.link.elf;
import ycxx.unit;

using ycxx::unit::check;
namespace obj = ycxx::obj;
namespace elf = ycxx::link::elf;
using obj::binding;
using obj::reloc_kind;
using obj::standard_section;

namespace {

std::array<obj::object, 2> fixture() {
  obj::object start;
  start.name = "start.o";
  start.arch = obj::target::aarch64_linux;
  const auto text = start.add_section(standard_section::text);
  const auto table = start.add_section(standard_section::data_const);
  start.define("_start", binding::global, text);
  const auto compute = start.reference("compute");
  const auto values = start.reference("values");
  const auto absent = start.reference("absent");
  start.symbols[absent].weak = true;
  auto& code = start.sections[text];
  code.emit32(0x94000000);  // bl compute
  code.relocate(reloc_kind::branch26, compute);
  code.emit32(0x90000001);  // adrp x1, values
  code.relocate(reloc_kind::page21, values);
  code.emit32(0xb9400022);  // ldr w2, [x1, :lo12:values+4]
  code.relocate(reloc_kind::pageoff12, values, 4);
  code.emit32(0x90000003);  // adrp x3, :got:values
  code.relocate(reloc_kind::got_page21, values);
  code.emit32(0xf9400063);  // ldr x3, [x3, :got_lo12:values]
  code.relocate(reloc_kind::got_pageoff12, values);
  code.emit32(0x91000024);  // add x4, x1, :lo12:values
  code.relocate(reloc_kind::pageoff12, values);
  const auto after = start.define("after", binding::local, text, 28);
  code.emit32(0x14000000);  // b after
  code.relocate(reloc_kind::branch26, after);
  code.emit32(0xd2800ba8);  // after: mov x8, #93
  code.emit32(0xd4000001);  // svc #0
  code.emit32(0x90000005);  // adrp x5, :got:absent
  code.relocate(reloc_kind::got_page21, absent);
  code.emit32(0xf94000a5);  // ldr x5, [x5, :got_lo12:absent]
  code.relocate(reloc_kind::got_pageoff12, absent);
  auto& pointers = start.sections[table];
  pointers.emit64(0);
  pointers.relocate(reloc_kind::abs64, values, 8);
  pointers.emit32(0);
  pointers.relocate(reloc_kind::prel32, compute);
  pointers.emit32(0);
  pointers.relocate(reloc_kind::abs32, values);

  obj::object other;
  other.name = "compute.o";
  other.arch = obj::target::aarch64_linux;
  const auto other_text = other.add_section(standard_section::text);
  const auto data = other.add_section(standard_section::data);
  other.define("compute", binding::global, other_text);
  other.sections[other_text].emit32(0xd65f03c0);  // ret
  other.define("values", binding::global, data);
  other.sections[data].align(3);
  for (std::uint32_t v : {3u, 5u, 7u, 9u}) other.sections[data].emit32(v);
  return {std::move(start), std::move(other)};
}

std::uint64_t field(std::span<const std::uint8_t> image, std::size_t offset, std::size_t width) {
  std::uint64_t value = 0;
  for (std::size_t i = 0; i < width; ++i) value |= std::uint64_t{image[offset + i]} << (8 * i);
  return value;
}

struct Load {
  std::uint64_t offset, address, file_size, memory_size, align;
  std::uint32_t flags;
};

std::vector<Load> loads(std::span<const std::uint8_t> image) {
  std::vector<Load> out;
  const auto phoff = field(image, 32, 8), count = field(image, 56, 2);
  for (std::uint64_t i = 0; i < count; ++i) {
    const auto at = phoff + 56 * i;
    if (field(image, at, 4) != 1) continue;
    out.push_back({field(image, at + 8, 8), field(image, at + 16, 8), field(image, at + 32, 8), field(image, at + 40, 8),
                   field(image, at + 48, 8), static_cast<std::uint32_t>(field(image, at + 4, 4))});
  }
  return out;
}

// The file offset of an address, through the load segment that maps it.
std::optional<std::uint64_t> offset_of(const std::vector<Load>& segments, std::uint64_t address) {
  for (const auto& l : segments)
    if (address >= l.address && address < l.address + l.file_size) return l.offset + (address - l.address);
  return std::nullopt;
}

std::int64_t sign_extend(std::uint64_t v, unsigned bits) {
  const auto m = std::uint64_t{1} << (bits - 1);
  return static_cast<std::int64_t>((v ^ m) - m);
}

void inspect(std::span<const std::uint8_t> image) {
  check(field(image, 16, 2) == 2 && field(image, 18, 2) == 183, "ET_EXEC for EM_AARCH64");
  const auto segments = loads(image);
  check(segments.size() == 3, "text, read-only and data segments");
  if (segments.size() != 3) return;
  for (std::size_t i = 0; i < segments.size(); ++i) {
    const auto& l = segments[i];
    check(l.align == 0x10000 && l.offset % 0x1000 == 0 && l.address % 0x10000 == l.offset % 0x10000,
          "segments are congruent with their file offsets modulo 64 KiB");
    if (i > 0)
      check(l.address / 0x10000 > (segments[i - 1].address + segments[i - 1].memory_size - 1) / 0x10000,
            "no two segments share a 64 KiB page");
  }
  const auto entry = field(image, 24, 8);
  const auto at = offset_of(segments, entry);
  check(at.has_value() && entry % 4 == 0, "the entry is in the text segment");
  if (!at) return;
  const auto word = [&](std::uint64_t i) { return static_cast<std::uint32_t>(field(image, *at + 4 * i, 4)); };
  // compute.o's .text follows start.o's, 4-byte aligned: _start is 44 bytes.
  const auto compute_address = entry + 44;
  check(static_cast<std::uint64_t>(entry + 4 * sign_extend(word(0) & 0x3ffffff, 26)) == compute_address &&
            (word(0) & 0xfc000000) == 0x94000000,
        "CALL26 reaches compute");
  const auto data_address = segments[2].address;  // values is the only data
  const auto page = [](std::uint64_t a) { return a & ~std::uint64_t{0xfff}; };
  const auto adrp = [&](std::uint32_t w, std::uint64_t pc) {
    const auto imm = ((w >> 29) & 3) | (((w >> 5) & 0x7ffff) << 2);
    return page(pc) + static_cast<std::uint64_t>(sign_extend(imm, 21) << 12);
  };
  check(adrp(word(1), entry + 4) == page(data_address), "ADR_PREL_PG_HI21 gives the data page");
  check(((word(2) >> 10) & 0xfff) == ((data_address + 4) & 0xfff) >> 2, "LDST32_ABS_LO12_NC is scaled by 4");
  check(adrp(word(3), entry + 12) == page(data_address) && (word(4) & 0xffc003ff) == 0x91000063 &&
            ((word(4) >> 10) & 0xfff) == (data_address & 0xfff),
        "a defined symbol's GOT access is relaxed to ADRP and ADD");
  const auto got = adrp(word(9), entry + 36) + ((word(10) >> 10) & 0xfff) * 8;
  const auto slot = offset_of(segments, got);
  check(slot && field(image, *slot, 8) == 0 && (word(10) & 0xffc003ff) == 0xf94000a5,
        "an undefined weak symbol's GOT slot holds zero");
  check(((word(5) >> 10) & 0xfff) == (data_address & 0xfff), "ADD_ABS_LO12_NC is unscaled");
  check(word(6) == 0x14000001, "JUMP26 to the next instruction");
  const auto pointers = offset_of(segments, segments[1].address);
  if (!pointers) return check(false, "read-only data is mapped");
  // The GOT comes first in the read-only segment, then .data.rel.ro.
  const auto table = *pointers + 8;
  check(field(image, table, 8) == data_address + 8, "ABS64 is S + A");
  check(static_cast<std::int64_t>(segments[1].address + 16 + sign_extend(field(image, table + 8, 4), 32)) ==
            static_cast<std::int64_t>(compute_address),
        "PREL32 is S - P");
  check(field(image, table + 12, 4) == data_address, "ABS32 holds a low address");
}

// _start calls a shared object's compute: BL reaches a thunk that loads the GLOB_DAT slot the
// loader fills, and branches there (#1991).
void dynamic_link() {
  obj::object caller;
  caller.name = "caller.o";
  caller.arch = obj::target::aarch64_linux;
  const auto text = caller.add_section(standard_section::text);
  caller.define("_start", binding::global, text);
  auto& code = caller.sections[text];
  code.emit32(0x94000000);  // bl compute
  code.relocate(reloc_kind::branch26, caller.reference("compute"));
  code.emit32(0xd2800ba8);  // mov x8, #93
  code.emit32(0xd4000001);  // svc #0
  elf::shared_object library{"libcompute.so", "libcompute.so", {{"compute", true, 2, false, 0x10000, 4}}, {}, {}, 183};
  const elf::dynamic_options dynamic{"/lib/ld-linux-aarch64.so.1", {library}};
  const std::array objects{caller};
  const auto image = elf::link(objects, "_start", &dynamic);
  check(image.has_value(), image ? "link against an AArch64 shared object" : image.error());
  if (!image) return;
  const auto segments = loads(*image);
  std::optional<std::uint64_t> rela, interpreter;
  const auto phoff = field(*image, 32, 8), count = field(*image, 56, 2);
  for (std::uint64_t i = 0; i < count; ++i) {
    const auto at = phoff + 56 * i;
    if (field(*image, at, 4) == 3) interpreter = field(*image, at + 8, 8);
    if (field(*image, at, 4) != 2) continue;
    const auto table = offset_of(segments, field(*image, at + 16, 8));
    check(table == field(*image, at + 8, 8), "PT_DYNAMIC's address maps to its file offset");
    for (auto entry = table.value_or(0); table && field(*image, entry, 8) != 0; entry += 16)
      if (field(*image, entry, 8) == 7) rela = offset_of(segments, field(*image, entry + 8, 8));
  }
  check(interpreter && std::string_view(reinterpret_cast<const char*>(image->data() + *interpreter)) ==
                           "/lib/ld-linux-aarch64.so.1",
        "PT_INTERP names the loader");
  if (!rela) return check(false, "DT_RELA is mapped");
  const auto entry = field(*image, 24, 8);
  const auto at = offset_of(segments, entry);
  if (!at) return check(false, "the entry is mapped");
  const auto bl = field(*image, *at, 4);
  const auto thunk = entry + static_cast<std::uint64_t>(4 * sign_extend(bl & 0x3ffffff, 26));
  const auto thunk_at = offset_of(segments, thunk);
  if (!thunk_at) return check(false, "the thunk is mapped");
  const auto adrp = field(*image, *thunk_at, 4), ldr = field(*image, *thunk_at + 4, 4);
  const auto imm = ((adrp >> 29) & 3) | (((adrp >> 5) & 0x7ffff) << 2);
  const auto slot = (thunk & ~std::uint64_t{0xfff}) + static_cast<std::uint64_t>(sign_extend(imm, 21) << 12) +
                    ((ldr >> 10) & 0xfff) * 8;
  check((adrp & 0x9f00001f) == 0x90000010 && (ldr & 0xffc003ff) == 0xf9400211 &&
            field(*image, *thunk_at + 12, 4) == 0xd61f0220,
        "the thunk loads its slot into x17 and branches there");
  check(field(*image, *rela, 8) == slot && field(*image, *rela + 8, 8) == ((std::uint64_t{1} << 32) | 1025),
        "the slot takes R_AARCH64_GLOB_DAT of compute");
  const auto& data = segments.back();
  check(slot >= data.address && slot + 8 <= data.address + data.file_size && (data.flags & 2) != 0,
        "the slot is writable");

  library.machine = 62;
  const elf::dynamic_options x86_64{"/lib/ld-linux-aarch64.so.1", {library}};
  const auto mixed = elf::link(objects, "_start", &x86_64);
  check(!mixed && mixed.error().contains("expected an ELF shared object of the link's machine"),
        "an x86-64 shared object is refused");
}

void rejects(std::span<const obj::object> objects, std::string_view reason) {
  const auto image = elf::link(objects, "_start");
  check(!image && image.error().contains(reason), reason);
}

}  // namespace

int main() {
  const auto objects = fixture();
  const auto image = elf::link(objects, "_start");
  check(image.has_value(), image ? "link the AArch64 fixture" : image.error());
  if (image) {
    inspect(*image);
    check(elf::link(objects, "_start") == image, "AArch64 links are byte identical");
  }

  auto bad = objects;
  bad[0].sections[0].relocs[2].addend = 2;  // ldr w2 of a 2-byte-aligned address
  rejects(bad, "not aligned to the access size");
  bad = objects;
  bad[0].sections[0].relocs[0].offset = 4;  // CALL26 on the ADRP
  bad[0].sections[0].relocs[1].offset = 0;
  rejects(bad, "the instruction is not B or BL");
  bad = objects;
  bad[0].sections[0].relocs[7].addend = 8;  // GDAT(absent + 8): a slot per symbol and addend
  rejects(bad, "with a nonzero addend is unsupported");
  bad = objects;
  bad[0].sections[0].bytes[16] = 0x63;  // the relaxed GOT access must be a 64-bit LDR: ldrb w3
  bad[0].sections[0].bytes[19] = 0x39;
  rejects(bad, "the instruction is not a 64-bit LDR");
  bad = objects;
  bad[1].arch = obj::target::x86_64_linux;
  rejects(bad, "compute.o: expected an AArch64 Linux object");
  bad = objects;
  bad[0].sections[0].relocs[0].kind = reloc_kind::x86_64_pc32;
  rejects(bad, "unsupported AArch64 ELF relocation kind");
  dynamic_link();
  return ycxx::unit::result("unit.elf_aarch64_link");
}
