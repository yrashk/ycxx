// C++ [basic.start.static], [dcl.init] and AMD64 psABI §3.1.2.
// The object records zero-fill extents. The compiler need not allocate their contents.
import std;
import ycxx.ast;
import ycxx.memory;
import ycxx.obj;
import ycxx.obj.elf;
import ycxx.obj.macho;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.trace;
import ycxx.unit;

namespace ast = ycxx::ast;
namespace obj = ycxx::obj;
namespace pl = ycxx::pipeline;
using ycxx::unit::check;

namespace {

constexpr pl::TuId tu{0};
constexpr std::uint64_t chunk = 2 * 1024 * 1024;

void check_storage(const obj::object& o, const ast::Target& target, bool serialized) {
  const bool darwin = target.object_format == ast::ObjectFormat::macho;
  const auto symbol = [&](std::string_view name) {
    const auto spelled = darwin ? std::format("_{}", name) : std::string(name);
    return std::ranges::find(o.symbols, std::string_view(spelled), &obj::symbol::name_view);
  };
  const auto section = [&](std::string_view name, std::uint64_t size) -> const obj::section* {
    const auto s = symbol(name);
    const auto label = std::format("{}: {}", target.triple, name);
    if (s == o.symbols.end() || !s->section || *s->section >= o.sections.size()) {
      check(false, label);
      return nullptr;
    }
    const auto& data = o.sections[*s->section];
    check(s->bind == obj::binding::global && s->offset + size <= data.size(), label);
    if (!serialized && !darwin) check(s->object_size == size, label);
    if (size >= 16 && target.architecture == ast::Architecture::x86_64)
      check(data.align_log2 >= 4 && s->offset % 16 == 0, label);
    return &data;
  };
  check(symbol("absent") == o.symbols.end(), "an unused extern allocates neither data nor a symbol");
  std::vector<std::pair<std::uint64_t, std::uint64_t>> ranges;
  const obj::section* bss = nullptr;
  for (const auto& [name, size] : std::array{
           std::pair{"first", chunk + 4}, std::pair{"second", chunk + 4}, std::pair{"third", chunk + 1}}) {
    const auto* data = section(name, size);
    if (!data) continue;
    check(data->is_zerofill() && data->bytes.empty() && (!bss || data == bss), name);
    bss = data;
    const auto offset = symbol(name)->offset;
    ranges.emplace_back(offset, offset + size);
  }
  std::ranges::sort(ranges);
  check(ranges.size() == 3 && ranges[0].second <= ranges[1].first && ranges[1].second <= ranges[2].first &&
        ranges.back().second == bss->size(), "distinct writable arrays occupy disjoint zero-fill ranges");
  const auto contents = [&](std::string_view name, obj::standard_section kind, std::vector<std::uint8_t> bytes) {
    const auto* data = section(name, bytes.size());
    if (!data) return;
    const auto expected = obj::section::standard(kind);
    const auto offset = symbol(name)->offset;
    check(data->name == expected.name && data->segment == expected.segment &&
          offset + bytes.size() <= data->bytes.size() &&
          std::ranges::equal(bytes, std::span(data->bytes).subspan(offset, bytes.size())), name);
  };
  contents("initialized", obj::standard_section::data, {0x5a, 0xff, 0, 0, 0});
  contents("read_only", obj::standard_section::rodata, {0, 0, 0, 0});
  if (const auto* data = section("address", 8)) {
    check(!data->is_zerofill() && std::ranges::any_of(data->relocs, [&](const obj::reloc& r) {
      return r.offset == symbol("address")->offset && r.symbol == std::uint32_t(symbol("first") - o.symbols.begin());
    }), "an all-zero placeholder with a relocation must remain initialized data");
  }
}

void zero_fill(const ast::Target& target) {
  pl::Session session;
  ycxx::pp::Config config;
  config.target = &target;
  const auto install = [&](std::string source) {
    session.set_source(tu, "zero.cpp", std::move(source), "zero.o", {}, config);
  };
  install(R"cpp(
extern "C" {
  extern int absent[524289];
  int first[524289];
  int second[524289];
  unsigned char third[2097153];
  unsigned char initialized[5] = {0x5a, 0xff};
  extern const unsigned char read_only[4] = {};
  constinit int *address = &first[0];
}
)cpp");
  // Measure just the Tu frame. A single materialized large array would
  // already exceed the allowance for the metadata of these six definitions.
  ycxx::trace::Live capture(false);
  const auto& compiled = session.get<pl::Tu>({tu}, &capture);
  const auto events = capture.take();
  const auto frame = std::ranges::find_if(events, [](const auto& e) { return e.kind == "Tu" && !e.running; });
  check(frame != events.end() && frame->alloc_bytes > 0 && frame->alloc_bytes < chunk,
        std::format("{}: Tu allocated {} bytes", target.triple, frame == events.end() ? 0 : frame->alloc_bytes));
  check(compiled.object.has_value(), pl::Tu::errors(compiled));
  if (!compiled.object) return;
  const auto& o = *compiled.object;
  check_storage(o, target, false);
  const bool elf = target.object_format == ast::ObjectFormat::elf;
  const auto bytes = elf ? obj::elf::write_object(o)
                         : std::expected<std::vector<std::uint8_t>, std::string>{obj::macho::write_object(o)};
  check(bytes && bytes->size() < 65536, "the object file stores array metadata without the zero-fill payload");
  if (!bytes) return;
  const auto decoded = elf ? obj::elf::read_object(*bytes, "zero.o") : obj::macho::read_object(*bytes, "zero.o");
  check(decoded.has_value(), "read the native zero-fill object");
  if (decoded) check_storage(*decoded, target, true);

  // #124. Weak Mach-O definitions must remain in content sections.
  install("inline int zeros[8]; int *keep() { return zeros; }");
  const auto& weak = session.get<pl::Tu>({tu}).object;
  check(weak.has_value(), "emit a referenced inline array");
  if (weak) {
    const auto name = elf ? "zeros" : "_zeros";
    const auto sym = std::ranges::find(weak->symbols, std::string_view(name), &obj::symbol::name_view);
    check(sym != weak->symbols.end() && sym->weak && sym->section, name);
    if (sym != weak->symbols.end() && sym->section) {
      const auto& data = weak->sections[*sym->section];
      check(data.is_zerofill() == elf && sym->offset + 32 <= data.size(), name);
      if (!elf && sym->offset + 32 <= data.bytes.size())
        check(std::ranges::all_of(std::span(data.bytes).subspan(sym->offset, 32),
                                  [](auto byte) { return byte == 0; }), name);
    }
  }

  install("extern int oversized[67108865];");
  const auto& declaration = session.get<pl::Tu>({tu});
  check(declaration.object && declaration.object->symbols.empty(), "an extern declaration needs no static storage");
  install("int oversized[67108865];");
  const auto& too_large = session.get<pl::Tu>({tu});
  check(!too_large.object && pl::Tu::errors(too_large).contains("a static object larger than 256 MiB"),
        "the native per-object limit also applies to uninitialized arrays");
  install("struct Record { int value; }; using Member = int Record::*; Member members[2];");
  const auto& members = session.get<pl::Tu>({tu});
  check(!members.object && pl::Tu::errors(members).contains("static storage containing pointers to members"),
        "member pointer null representations stay outside the zero-fill shortcut");
}

}  // namespace

int main() {
  check(ycxx::memory::installed() && ycxx::memory::counting(), "count backend allocations");
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    zero_fill(*target);
  return ycxx::unit::result("pipeline.zero_fill");
}
