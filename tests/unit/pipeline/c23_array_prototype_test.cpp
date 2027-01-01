import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.ir;
import ycxx.ir.l2;
import ycxx.ir.lower;
import ycxx.lex;
import ycxx.obj;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.sema;
import ycxx.trace;
import ycxx.unit;

namespace ast = ycxx::ast;
namespace lex = ycxx::lex;
namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
namespace trace = ycxx::trace;
using ycxx::unit::check;

namespace c23_array_prototype_test {

// #3855. Ask the same layout query about the named and tagless definitions.
struct EnumFieldLayouts {
  using Key = pl::TuId;
  using Value = std::vector<std::vector<std::uint64_t>>;

  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& shapes = co_await cx.fetch<pl::UnitShapes>(tu);
    const auto& index = co_await cx.fetch<pl::UnitShapeIndex>(tu);
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    auto& world = *pl::universe().world_for(*source.config.target);
    pl::QueryLayout layout(cx, shapes, index, *source.config.target, source.config.compatibility);
    Value result;
    for (const auto& shape : shapes.classes) {
      const auto type = world.ins.intern_type(ast::TClass{shape.entity});
      const auto size = layout.type(type);
      if (size.kind != ycxx::ir::TypeKind::record) co_return Value{};
      result.push_back({size.size, size.align});
      for (std::uint32_t i = 0; i < shape.fields.size(); ++i)
        result.back().push_back(layout.step(type, {ycxx::ir::Step::field, i}).offset);
    }
    co_return result;
  }
};

}  // namespace c23_array_prototype_test

namespace {

constexpr pl::TuId c{0}, cpp{1};
constexpr auto header_path = "/c23-array-prototype/inspect.h";

// #3509, N3096 §§6.2.1/4,7, 6.7.6.2/4–5 and 6.7.6.3/6.
// Retain the placed trace and navigation controls from 43e454b52.
std::string trace_value(pl::Session& session, pl::TuId tu) {
  trace::Live capture;
  session.get<pl::TuFront>(tu, &capture);
  const auto events = capture.take();
  const auto end = std::ranges::find_if(events, [](const trace::Event& event) {
    return event.kind == "TuFront" && !event.running;
  });
  if (end == events.end()) return {};
  const auto json = trace::json_line(*end);
  for (const auto line : std::views::split(end->value, '\n')) {
    const std::string_view detail(line);
    if (detail.starts_with("C prototype "))
      check(json.contains(detail), "interactive and JSON events contain the same placed prototype detail");
  }
  return end->value;
}

auto definition(pl::Session& session, pl::TuId tu, std::string_view path, std::size_t byte) {
  return session.get<pl::DefinitionAt>({tu, pp::path_id(path), static_cast<std::uint32_t>(byte)});
}

void inputs(pl::Session& session, std::string header) {
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &ast::x86_64_linux;
  session.set_source(c, "/c23-array-prototype/caller.c",
      "#include \"inspect.h\"\nint inspect(int count, const int *values);\nint main(void) { return 47; }\n",
      "caller.o", {}, config);
  config.standard = lex::SourceStandard::cxx26;
  session.set_source(cpp, "/c23-array-prototype/pointer.cpp",
      "extern \"C\" int inspect(int count, const int *values);\n", "pointer.o", {}, config);
  session.db().set<pp::FileContent>(pp::path_id(header_path), std::move(header));
}

std::optional<ast::QualType> signature(pl::Session& session, pl::TuId tu, std::string_view name = "inspect") {
  const auto& unit = session.get<pl::TuUnit>(tu);
  for (const auto& entity : unit.entities)
    if (entity.name == name) return session.interners().canonical(entity.type);
  return std::nullopt;
}

std::optional<std::vector<std::uint8_t>> image(pl::Session& session) {
  const auto& native = session.get<pl::Tu>({c});
  if (!native.object || !native.errors.empty()) return std::nullopt;
  auto linked = pl::link_executable(std::span(&*native.object, 1), "array-prototype");
  if (!linked) return std::nullopt;
  return std::move(*linked);
}

// #3855. N3096 §§6.7.2.1–3 and 6.7.8. Adapt b6a53171e and 01e77ed26
// to the published record and typedef sites in the current session.
void enum_typedef_record_members(const ast::Target& target, ast::Compatibility mode) {
  using c23_array_prototype_test::EnumFieldLayouts;
  constexpr pl::TuId tu{0};
  constexpr auto file = "/c23-enum-members/module.c";
  constexpr auto header = "/c23-enum-members/fields.h";
  const std::string definitions =
      "typedef enum { latch_lo = -5, latch_hi = 6 } Latch;\n"
      "typedef Latch LatchView;\n"
      "typedef enum { phase_dry = 2, phase_wet = 6 } Phase;\n"
      "struct Housing { char flag; const volatile LatchView latch; Phase phase; char end; };\n";
  const std::string repeated =
      "struct Housing { char flag; volatile const Latch latch; Phase phase; char end; };\n";
  const std::string tagless = "typedef struct { char flag; Phase phase; char end; } PhaseBox;\n";
  const auto initial = definitions + repeated + tagless;
  auto edited = "\n" + initial;
  edited.replace(edited.find("-5"), 2, " 5");
  const auto set_header = [&](pl::Session& session, const std::string& content) {
    session.db().set<pp::FileContent>(pp::path_id(header), content);
  };
  const auto init = [&](pl::Session& session, const std::string& content) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, file, "#include \"fields.h\"\n", "module.o", {}, std::move(config));
    set_header(session, content);
  };

  struct Snapshot {
    std::array<ast::Fp128, 4> identities;
    std::array<ast::Fp128, 3> written_fields;
    ast::Fp128 latch_compatible;
    bool operator==(const Snapshot&) const = default;
  };
  const auto observe = [&](pl::Session& session, ast::Builtin choice, std::string_view content) -> std::optional<Snapshot> {
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& enums = front.shapes.enums;
    const auto& records = front.shapes.classes;
    if (front.has_errors() || enums.size() != 2 || records.size() != 2 || records[0].fields.size() != 4 ||
        records[1].fields.size() != 3) {
      check(false, std::format("publish two enums, one repeated tag and one tagless record on {}", target.triple));
      return std::nullopt;
    }
    auto& in = session.interners();
    const auto latch = in.intern_type(ast::TEnum{enums[0].entity});
    const auto phase = in.intern_type(ast::TEnum{enums[1].entity});
    const auto written_as = [&](ast::QualType field, ast::QualType canonical, std::string_view name) {
      if (!in.types.is<ast::STypedef>(field) || in.canonical(field) != canonical) return false;
      const auto alias = in.types.get<ast::STypedef>(field).alias;
      const auto declared = std::ranges::find_if(front.declared, [&](const auto& site) { return site.first == alias; });
      return declared != front.declared.end() &&
             session.byte_offset(tu, declared->second) == content.find(std::string(name) + ';');
    };
    const auto& named = records[0].fields;
    const auto& anonymous = records[1].fields;
    check(latch != phase && enums[0].underlying == ast::builtin(in, choice) &&
          enums[1].underlying == ast::builtin(in, ast::Builtin::unsigned_int) &&
          written_as(named[1], in.qualified(latch, ast::Cv::const_volatile), "LatchView") &&
          written_as(named[2], phase, "Phase") && written_as(anonymous[1], phase, "Phase"),
          "enum fields retain their written typedef and qualified nominal type independently of the compatible integer");
    check(session.get<EnumFieldLayouts>(tu) == EnumFieldLayouts::Value{
              {16, 4, 0, 4, 8, 12}, {12, 4, 0, 4, 8}},
          "signed and unsigned enum fields use the chosen integer size and alignment in both record paths");
    const auto& object = session.get<pl::Tu>({tu}).object;
    check(object && object->symbols.empty(), "type-only enum fields generate no native symbols");
    return Snapshot{{in.entities.fp(enums[0].entity), in.entities.fp(enums[1].entity),
                     in.entities.fp(records[0].entity), in.entities.fp(records[1].entity)},
                    {in.types.fp(named[1]), in.types.fp(named[2]), in.types.fp(anonymous[1])}, in.types.fp(enums[0].underlying)};
  };

  pl::Session resident;
  init(resident, initial);
  const auto before = observe(resident, ast::Builtin::int_, initial);
  const auto object = resident.get<pl::Tu>({tu}).object;
  set_header(resident, edited);
  const auto after = observe(resident, ast::Builtin::unsigned_int, edited);
  pl::Session cold;
  init(cold, edited);
  check(before && after && before->identities == after->identities && before->written_fields == after->written_fields &&
        before->latch_compatible != after->latch_compatible &&
        after == observe(cold, ast::Builtin::unsigned_int, edited) && resident.get<pl::Tu>({tu}).object == object &&
        cold.get<pl::Tu>({tu}).object == object,
        "a source and value edit preserves enum and record identities and agrees with an isolated compilation");

  const auto reject = [&](const std::string& input, std::string_view diagnostic, std::string_view site,
                          std::uint32_t prior_line, std::uint32_t prior_column) {
    set_header(resident, input);
    const auto& invalid = resident.get<pl::TuFront>(tu);
    check(invalid.has_errors() && invalid.shapes.classes.empty() && invalid.messages.size() == 1 &&
          invalid.messages.front().text.contains(diagnostic) && invalid.messages.front().where.ends_with(site) &&
          invalid.messages.front().notes.size() == 1 && invalid.messages.front().notes.front().source &&
          invalid.messages.front().notes.front().source->file == header &&
          invalid.messages.front().notes.front().source->first.line == prior_line &&
          invalid.messages.front().notes.front().source->first.column == prior_column &&
          !resident.get<pl::Tu>({tu}).object, "a conflicting enum field points to both declarations and removes the record");
  };
  reject(definitions + "typedef enum { lower = -5, upper = 6 } Other;\n"
                       "struct Housing { char flag; const volatile Other latch; Phase phase; char end; };\n",
         "incompatible", "fields.h:6:8", 4, 8);
  reject(definitions + "struct Housing { char flag; const volatile int latch; Phase phase; char end; };\n",
         "incompatible", "fields.h:5:8", 4, 8);
  reject("typedef enum { gate_closed = -1, gate_open = 1 } Gate;\n"
         "struct Valve {\n    Gate inlet;\n    volatile Gate inlet;\n};\n",
         "duplicate C record member name", "fields.h:4:19", 3, 10);
  set_header(resident, initial);
  check(before && observe(resident, ast::Builtin::int_, initial) == before && object &&
        resident.get<pl::Tu>({tu}).object == object,
        "repair restores the nominal fields, layout and native output");
}

// #4522. N3096 §§6.2.3 and 6.7.2.1–3. The compatible integer can
// change independently of both the nominal field type and the ABI offsets.
void enum_tag_record_members(const ast::Target& target, ast::Compatibility mode) {
  using c23_array_prototype_test::EnumFieldLayouts;
  constexpr auto file = "/enum-tag/entry.c";
  constexpr auto header = "/enum-tag/layout.h";
  const std::string initial =
      "typedef int Mode;\n"
      "enum Mode { First = 1, Last = First + 7 };\n"
      "enum Other { Ready };\n"
      "struct Entry { char prefix[1]; enum Mode mode; const enum Mode frozen; "
      "volatile enum Mode live; unsigned long tail; };\n";
  auto negative = initial;
  negative.insert(negative.find("1,"), "-");
  auto padded = "\n" + negative;
  padded.replace(padded.find("[1]"), 3, "[9]");
  const auto open = [&](pl::Session& s) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    s.set_source(c, file, "#include \"layout.h\"\n", "entry.o", {}, config);
  };
  const auto edit = [&](pl::Session& s, const std::string& text) {
    s.db().set<pp::FileContent>(pp::path_id(header), text);
  };
  pl::Session warm;
  open(warm);
  std::optional<ast::Fp128> identity;
  const auto verify = [&](const std::string& text, ast::Builtin integer, bool wide) {
    pl::Session cold;
    open(cold);
    for (auto* session : {&warm, &cold}) {
      edit(*session, text);
      const auto& front = session->get<pl::TuFront>(c);
      const auto& enums = front.shapes.enums;
      const auto& records = front.shapes.classes;
      if (front.has_errors() || enums.size() != 2 || records.size() != 1 || records[0].fields.size() != 5) {
        check(false, "publish both enum tags and the five fields of Entry");
        continue;
      }
      auto& in = session->interners();
      const auto tag = in.intern_type(ast::TEnum{enums[0].entity});
      const auto& fields = records[0].fields;
      if (!identity) identity = in.types.fp(tag);
      check(in.types.fp(tag) == *identity && enums[0].entity != enums[1].entity &&
            enums[0].underlying == ast::builtin(in, integer) &&
            enums[1].underlying == ast::builtin(in, ast::Builtin::unsigned_int) &&
            fields[1] == tag && fields[2] == in.qualified(tag, ast::Cv::const_) &&
            fields[3] == in.qualified(tag, ast::Cv::volatile_),
            "the tag wins over the ordinary typedef and retains independent field qualifications");
      for (auto spelling : {"Mode mode", "Mode frozen", "Mode live"}) {
        const auto site = definition(*session, c, header, text.find(spelling) + 3);
        check(site && site->path == header && site->offset == text.find("Mode {"),
              "each field type navigates to the current enum tag, not the ordinary name");
      }
      const EnumFieldLayouts::Value expected = wide ? EnumFieldLayouts::Value{{32, 8, 0, 12, 16, 20, 24}}
                                                   : EnumFieldLayouts::Value{{24, 8, 0, 4, 8, 12, 16}};
      const auto& object = session->get<pl::Tu>({c}).object;
      check(session->get<EnumFieldLayouts>(c) == expected && object && object->symbols.empty(),
            "the shared layout query follows the prefix edit without emitting any type-only symbols");
    }
    check(warm.get<pl::Tu>({c}).object == cold.get<pl::Tu>({c}).object,
          "header edits agree with an isolated native compilation");
  };
  verify(initial, ast::Builtin::unsigned_int, false);
  verify(negative, ast::Builtin::int_, false);
  verify(padded, ast::Builtin::int_, true);
  const auto reject = [&](const std::string& text, std::string_view marker, std::string_view prior = {}) {
    edit(warm, text);
    const auto& front = warm.get<pl::TuFront>(c);
    const auto where = std::format("layout.h:1:{}", text.rfind(marker) + 1);
    check(front.has_errors() && front.messages.size() == 1 && front.messages.front().where.ends_with(where) &&
          !warm.get<pl::Tu>({c}).object, text);
    if (prior.empty() || front.messages.empty()) return;
    const auto& notes = front.messages.front().notes;
    check(notes.size() == 1 && notes.front().source && notes.front().source->file == header &&
          notes.front().source->first.line == 1 && notes.front().source->first.column == text.find(prior) + 1,
          "member or tag collision identifies the original declaration");
  };
  reject("struct Entry { enum Unknown field; };", "Unknown");
  reject("struct Mode; struct Entry { enum Mode field; };", "Mode", "Mode");
  reject("enum Mode : int { A }; struct Entry { enum Mode field; };", "Mode");
  const std::string prefix = "enum Mode { A }; struct Entry { enum Mode ";
  reject(prefix + "field; enum Mode field; };", "field", "field");
  reject(prefix + "*ptr; };", "*");
  reject(prefix + "values[2]; };", "[");
  reject(prefix + "a, b; };", ",");
  verify(initial, ast::Builtin::unsigned_int, false);
}

// #3657, #3805. Adapt 7b4e6d9c1 to the shared trace and JSON checks.
void gnu_const_prototype_trace() {
  constexpr auto file = "/c23-gnu-const/caller.c";
  constexpr auto header = "/c23-gnu-const/api.h";
  constexpr std::string_view attributed =
      "#define CONTRACT __attribute__((__const__))\n"
      "extern int packet_value(int) __attribute__((__nothrow__)) CONTRACT;\n";
  constexpr std::string_view plain = "extern int packet_value(int) __attribute__((__nothrow__));\n";
  constexpr std::string_view root =
      "#include \"api.h\"\nextern int packet_value(int);\n"
      "int forward(int code) { return packet_value(code); }\n";
  for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &ast::x86_64_linux;
    const auto prepare = [&](pl::Session& session, std::string text) {
      session.set_source(c, file, std::string(root), "caller.o", {}, config);
      session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
    };
    const auto trace = [&](pl::Session& session) { return trace_value(session, c); };
    pl::Session warm;
    prepare(warm, std::string(attributed));
    auto cpp_config = config;
    cpp_config.standard = lex::SourceStandard::cxx26;
    warm.set_source(cpp, "/c23-gnu-const/control.cpp", "extern \"C\" int packet_value(int);\n",
                    "control.o", {}, cpp_config);
    const auto cpp_object = warm.get<pl::Tu>({cpp}).object;
    const auto detail = trace(warm);
    const auto type = signature(warm, c, "packet_value");
    const auto cpp_type = signature(warm, cpp, "packet_value");
    auto& in = warm.interners();
    if (type && cpp_type && in.types.is<ast::TFunction>(*type) && in.types.is<ast::TFunction>(*cpp_type)) {
      const bool spec = mode == ast::Compatibility::spec;
      auto normalized = in.types.get<ast::TFunction>(*cpp_type);
      check(normalized.linkage == (spec ? ast::LangLinkage::c : ast::LangLinkage::cxx) &&
            in.types.get<ast::TFunction>(*type).linkage == ast::LangLinkage::c && (*type == *cpp_type) == spec,
            "extern C function types respect the C++ compatibility profile");
      normalized.linkage = ast::LangLinkage::c;
      check(in.intern_type(normalized) == *type, "C and C++ packet_value types agree after linkage normalization");
    } else {
      check(false, "both packet_value declarations have function types");
    }
    const auto object = warm.get<pl::Tu>({c}).object;
    check(type && object &&
          std::ranges::count_if(object->symbols, [](const auto& symbol) {
            return symbol.name_view() == "packet_value" && !symbol.defined();
          }) == 1 &&
          detail.contains("__nothrow__ at /c23-gnu-const/api.h:2:45") &&
          detail.contains("const at /c23-gnu-const/api.h:2:59 (spelled at /c23-gnu-const/api.h:1:33)"),
          "trace canonical const at both original sites and preserve the ordinary native call symbol");

    auto pure = std::string(attributed);
    pure.replace(pure.find("__const__"), 9, "__pure__");
    warm.db().set<pp::FileContent>(pp::path_id(header), pure);
    const auto pure_detail = trace(warm);
    check(type && object && pure_detail.contains("__pure__ at /c23-gnu-const/api.h:2:59 "
          "(spelled at /c23-gnu-const/api.h:1:33)") && !pure_detail.contains("const at ") &&
          signature(warm, c, "packet_value") == type && warm.get<pl::Tu>({c}).object == object,
          "switching the GNU contract preserves the native C call");
    check(cpp_type && cpp_object && warm.get<pl::Tu>({cpp}).object == cpp_object &&
          signature(warm, cpp, "packet_value") == cpp_type && !trace_value(warm, cpp).contains("C prototype"),
          "switching the GNU contract preserves the independent C++ declaration");
    warm.db().set<pp::FileContent>(pp::path_id(header), pure +
        "extern int packet_value(int) __attribute__((const));\n");
    const auto& bad = warm.get<pl::TuFront>(c);
    check(bad.has_errors() && bad.messages.size() == 1 &&
          bad.messages.front().where.ends_with("api.h:3:45") && bad.messages.front().notes.size() == 1 &&
          bad.messages.front().notes.front().source && bad.messages.front().notes.front().source->first.line == 2 &&
          bad.messages.front().notes.front().source->first.column == 59 && !warm.get<pl::Tu>({c}).object,
          "mixed purity diagnoses both the const token and the first macro invocation and clears old output");
    warm.db().set<pp::FileContent>(pp::path_id(header), std::string(plain));
    check(type && object && !trace(warm).contains("GNU attribute") && signature(warm, c, "packet_value") == type &&
          warm.get<pl::Tu>({c}).object == object,
          "removing const from the resident header preserves the native object and C function type");

    const auto moved = "\n" + std::string(attributed);
    warm.db().set<pp::FileContent>(pp::path_id(header), moved);
    pl::Session cold;
    prepare(cold, moved);
    const auto restored = trace(warm);
    check(object && restored.contains("const at /c23-gnu-const/api.h:3:59 (spelled at /c23-gnu-const/api.h:2:33)") &&
          trace(cold) == restored && warm.get<pl::Tu>({c}).object == object && cold.get<pl::Tu>({c}).object == object,
          "cold and resident traces agree on the attribute's moved sites and unchanged code generation");
  }
}

// #3757. Preserve both macro sites from b8415c571 through edits and recovery.
void gnu_malloc_prototype_trace(const ast::Target& target) {
  constexpr auto file = "/c23-gnu-malloc/consumer.c";
  constexpr auto header = "/c23-gnu-malloc/declarations.h";
  constexpr std::string_view root = "#include \"declarations.h\"\nextern char *clone_buffer(const char *);\n";
  constexpr std::string_view contracts =
      "#define CONTRACT __attribute__((__nothrow__, __malloc__, __nonnull__(1)))\n"
      "extern char *clone_buffer(const char *text) CONTRACT;\n";
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    const auto prepare = [&](pl::Session& session, const std::string& text) {
      session.set_source(c, file, std::string(root), "consumer.o", {}, config);
      session.db().set<pp::FileContent>(pp::path_id(header), text);
    };
    const auto detail = [&](pl::Session& session) { return trace_value(session, c); };
    pl::Session warm;
    prepare(warm, std::string(contracts));
    const auto first = detail(warm);
    const auto prototype = signature(warm, c, "clone_buffer");
    const auto object = warm.get<pl::Tu>({c}).object;
    check(prototype && object && object->symbols.empty() &&
          first.contains("__nothrow__ at /c23-gnu-malloc/declarations.h:2:45 (spelled at /c23-gnu-malloc/declarations.h:1:33)") &&
          first.contains("__malloc__ at /c23-gnu-malloc/declarations.h:2:45 (spelled at /c23-gnu-malloc/declarations.h:1:46)") &&
          first.contains("__nonnull__ at /c23-gnu-malloc/declarations.h:2:45 (spelled at /c23-gnu-malloc/declarations.h:1:58)"),
          "trace both locations for each written neighboring attribute, with no declaration-only native symbols");

    const auto plain = std::string(contracts).replace(contracts.find("__malloc__, "), sizeof("__malloc__, ") - 1, "");
    warm.db().set<pp::FileContent>(pp::path_id(header), plain);
    check(!detail(warm).contains("GNU attribute __malloc__") && signature(warm, c, "clone_buffer") == prototype &&
          warm.get<pl::Tu>({c}).object == object, "removing the attribute preserves the signature and native object");
    auto invalid = std::string(contracts);
    invalid.insert(invalid.find("__malloc__") + std::string_view("__malloc__").size(), "(2)");
    warm.db().set<pp::FileContent>(pp::path_id(header), invalid);
    const auto& bad = warm.get<pl::TuFront>(c);
    check(bad.has_errors() && bad.messages.size() == 1 &&
          bad.messages.front().where.ends_with("declarations.h:2:45") && !warm.get<pl::Tu>({c}).object,
          "a nonempty malloc argument diagnoses the macro invocation and removes stale output");
    const auto moved = "\n" + std::string(contracts);
    warm.db().set<pp::FileContent>(pp::path_id(header), moved);
    pl::Session cold;
    prepare(cold, moved);
    const auto updated = detail(warm);
    check(updated.contains("__malloc__ at /c23-gnu-malloc/declarations.h:3:45 (spelled at /c23-gnu-malloc/declarations.h:2:46)") &&
          detail(cold) == updated && warm.get<pl::Tu>({c}).object == object && cold.get<pl::Tu>({c}).object == object,
          "cold and resident traces place the restored macro attribute at the updated source lines");
    warm.db().set<pp::FileContent>(pp::path_id(header), std::string(contracts));
    check(detail(warm) == first && signature(warm, c, "clone_buffer") == prototype &&
          warm.get<pl::Tu>({c}).object == object, "repair restores both sites and the original symbol-free object");
  }
}

// #3812. Preserve the two macro sites from cc6d91a1a through edits and recovery.
void gnu_warn_unused_result_prototype_trace(const ast::Target& target) {
  constexpr auto file = "/c23-gnu-unused-result/consumer.c";
  constexpr auto header = "/c23-gnu-unused-result/api.h";
  constexpr std::string_view contracts = R"c23(// Specialize the direct declaration path without system headers.
typedef __SIZE_TYPE__ Extent;
#define STABLE_CALL __attribute__((__nothrow__))
#define REPORT_RESULT __attribute__((__warn_unused_result__()))

extern void *resize_region(void *base, Extent length) STABLE_CALL REPORT_RESULT;
)c23";
  constexpr std::string_view root =
      "#include \"api.h\"\nextern void *resize_region(void *base, Extent length);\n";
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &target;
    const auto prepare = [&](pl::Session& session, std::string text) {
      session.set_source(c, file, std::string(root), "consumer.o", {}, config);
      session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
    };
    const auto detail = [&](pl::Session& session) { return trace_value(session, c); };
    pl::Session resident;
    prepare(resident, std::string(contracts));
    const auto first = detail(resident);
    const auto prototype = signature(resident, c, "resize_region");
    const auto object = resident.get<pl::Tu>({c}).object;
    check(prototype && object && object->symbols.empty() &&
          first.contains("__nothrow__ at /c23-gnu-unused-result/api.h:6:55 (spelled at /c23-gnu-unused-result/api.h:3:36)") &&
          first.contains("__warn_unused_result__ at /c23-gnu-unused-result/api.h:6:67 (spelled at /c23-gnu-unused-result/api.h:4:38)"),
          "trace both written attributes and macro locations with no declaration-only native symbols");

    const auto plain = std::string(contracts).erase(contracts.rfind(" REPORT_RESULT;"), sizeof(" REPORT_RESULT") - 1);
    resident.db().set<pp::FileContent>(pp::path_id(header), plain);
    check(!detail(resident).contains("GNU attribute") && signature(resident, c, "resize_region") == prototype &&
          resident.get<pl::Tu>({c}).object == object,
          "removing the contract preserves the canonical C type and native object");

    auto broken = std::string(contracts);
    broken.insert(broken.find("__warn_unused_result__()") + std::string_view("__warn_unused_result__(").size(), "2");
    resident.db().set<pp::FileContent>(pp::path_id(header), broken);
    const auto& bad = resident.get<pl::TuFront>(c);
    check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().where.ends_with("api.h:6:67") &&
          !resident.get<pl::Tu>({c}).object, "a nonempty macro argument points to the invocation and clears stale output");

    const auto moved = "\n" + std::string(contracts);
    resident.db().set<pp::FileContent>(pp::path_id(header), moved);
    pl::Session cold;
    prepare(cold, moved);
    const auto restored = detail(resident);
    check(restored.contains("__warn_unused_result__ at /c23-gnu-unused-result/api.h:7:67 (spelled at /c23-gnu-unused-result/api.h:5:38)") &&
          detail(cold) == restored && resident.get<pl::Tu>({c}).object == object && cold.get<pl::Tu>({c}).object == object,
          "attribute removal and relocation preserve cold/resident type, object and trace semantics");
  }
}

void gnu_noreturn_prototype_trace(const ast::Target& target) {
  constexpr auto file = "/c23-gnu-noreturn/caller.c";
  constexpr auto header = "/c23-gnu-noreturn/api.h";
  constexpr std::string_view contracts =
      "#define TERMINATES __attribute__((__noreturn__()))\n"
      "extern int stop(int) __attribute__((__nothrow__)) TERMINATES;\n";
  constexpr std::string_view root =
      "#include \"api.h\"\nextern int stop(int);\nint forward(int n) { return stop(n); }\n";
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &target;
    const auto prepare = [&](pl::Session& session, std::string text) {
      session.set_source(c, file, std::string(root), "caller.o", {}, config);
      session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
    };
    const auto detail = [&](pl::Session& session) { return trace_value(session, c); };
    pl::Session warm;
    prepare(warm, std::string(contracts));
    const auto first = detail(warm);
    const auto type = signature(warm, c, "stop");
    const auto object = warm.get<pl::Tu>({c}).object;
    check(type && object && first.find("__nothrow__ at") < first.find("__noreturn__ at") &&
          first.contains("__nothrow__ at /c23-gnu-noreturn/api.h:2:37") &&
          first.contains("__noreturn__ at /c23-gnu-noreturn/api.h:2:51 (spelled at /c23-gnu-noreturn/api.h:1:35)"),
          "trace both attributes and both macro locations through a plain redeclaration and direct call");

    const auto plain = std::string(contracts).replace(contracts.rfind(" TERMINATES;"), sizeof(" TERMINATES") - 1, "");
    warm.db().set<pp::FileContent>(pp::path_id(header), plain);
    check(!detail(warm).contains("GNU attribute") && signature(warm, c, "stop") == type && warm.get<pl::Tu>({c}).object == object,
          "the resident caller has the same type and object after the annotation is removed");

    auto broken = std::string(contracts);
    broken.insert(broken.find("__noreturn__()") + std::string_view("__noreturn__(").size(), "7");
    warm.db().set<pp::FileContent>(pp::path_id(header), broken);
    const auto& bad = warm.get<pl::TuFront>(c);
    check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().where.ends_with("api.h:2:51") &&
          !warm.get<pl::Tu>({c}).object, "a nonempty noreturn argument invalidates output at the macro invocation");

    const auto moved = "\n" + std::string(contracts);
    warm.db().set<pp::FileContent>(pp::path_id(header), moved);
    pl::Session cold;
    prepare(cold, moved);
    const auto restored = detail(warm);
    check(restored.contains("__noreturn__ at /c23-gnu-noreturn/api.h:3:51 (spelled at /c23-gnu-noreturn/api.h:2:35)") &&
          detail(cold) == restored && warm.get<pl::Tu>({c}).object == object && cold.get<pl::Tu>({c}).object == object,
          "cold and resident traces place the restored GNU attribute at the moved source locations");
  }
}

// #3883. N3096 §§6.2.7, 6.7.3/11, 6.7.6.1/2, 6.7.6.3/14 and 6.7.8/3.
// Adapt the navigation and use controls from 1de8e85d0 and ec54a47db.
void enum_pointer_prototype_source_facts(const ast::Target& target, ast::Compatibility mode) {
  constexpr pl::TuId tu{0};
  constexpr auto file = "/c23-enum-pointer/consumer.c";
  constexpr auto header = "/c23-enum-pointer/api.h";
  // #4852. Use an unqualified mixed pair to inspect Clang's integer composite.
  // Equally qualified mixed pairs are checked separately in both orders below.
  const bool integer = mode == ast::Compatibility::clang;
  const std::string cv = integer ? "" : "const volatile ";
  const std::string types = "typedef enum { TaskIdle = 0, TaskFailed = 7 } TaskStatus;\n"
                            "typedef enum { OtherIdle = 0, OtherFailed = 7 } OtherStatus;\n"
                            "typedef TaskStatus TaskAlias;\n"
                            "typedef " + cv + "TaskAlias ReadStatus;\n";
  const std::string root = "#include \"api.h\"\n";
  const std::string ordinary = "extern int consume(" + cv + "unsigned int *);\n";
  const std::string alias = "extern int consume(ReadStatus *const item);\n";
  const std::string spelled = "extern int consume(" + cv + "TaskStatus *);\n";
  const auto forward = root + ordinary + alias + spelled;
  const auto reverse = root + spelled + alias + ordinary;
  // Only CV on the pointer object is adjusted away. N3096 §§6.7.6.1p2, 6.7.6.3p14
  // and N3220 §§6.7.7.2p2, 6.7.7.4p14.
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto open = [&](pl::Session& session, const std::string& text, const std::string& includes) {
    session.db().set<pp::FileContent>(pp::path_id(header), includes);
    session.set_source(tu, file, text, "enum-pointer.o", {}, config);
  };
  const auto function = [&](pl::Session& session) -> std::optional<pl::Entity> {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entity = std::ranges::find(unit.entities, std::string_view("consume"), &pl::Entity::name);
    return entity == unit.entities.end() ? std::nullopt : std::optional{*entity};
  };
  struct Snapshot {
    ast::Fp128 signature, pointee;
    std::string trace;
    bool operator==(const Snapshot&) const = default;
  };
  const auto observe = [&](pl::Session& session, const std::string& text, const std::string& includes,
                           unsigned alias_line) -> std::optional<Snapshot> {
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& in = session.interners();
    const auto entity = function(session);
    if (front.has_errors() || !entity || !in.types.is<ast::TFunction>(entity->type) || front.shapes.enums.size() != 2)
      return std::nullopt;
    const auto type = in.types.get<ast::TFunction>(entity->type);
    const auto parameters = in.seqs.elements(type.params);
    if (type.linkage != ast::LangLinkage::c || parameters.size() != 1 || !ast::is_pointer(in, parameters.front()) ||
        ast::cv_of(parameters.front()) != ast::Cv::none)
      return std::nullopt;
    const auto pointee = in.canonical(ast::pointee_of(in, parameters.front()));
    if (ast::builtin_of(in, front.shapes.enums.front().underlying) != ast::Builtin::unsigned_int)
      return std::nullopt;
    if (integer) {
      if (pointee != front.shapes.enums.front().underlying) return std::nullopt;
    } else if (!in.types.is<ast::TEnum>(pointee) || ast::cv_of(pointee) != ast::Cv::const_volatile ||
               in.types.get<ast::TEnum>(pointee).entity != front.shapes.enums.front().entity) {
      return std::nullopt;
    }
    const auto reference = definition(session, tu, file, text.find("ReadStatus"));
    const auto& object = session.get<pl::Tu>({tu}).object;
    const auto trace = front.source_declaration_trace;
    if (!reference || reference->path != header || reference->offset != includes.find("ReadStatus") ||
        !trace.contains(std::format("C prototype enum typedef ReadStatus at {}:3:20 declared at {}:{}:{}",
            file, header, alias_line, 19 + cv.size())) || !trace.contains("compatible with unsigned int") || !object ||
        !object->symbols.empty() || std::ranges::any_of(object->sections, [](const auto& section) { return !section.relocs.empty(); }))
      return std::nullopt;
    return Snapshot{in.types.fp(entity->type), in.types.fp(pointee), trace};
  };

  pl::Session resident;
  open(resident, root + ordinary, types);
  const auto scalar = function(resident);
  open(resident, forward, types);
  const auto mixed = function(resident);
  const auto initial = observe(resident, forward, types, 4);
  const auto object = resident.get<pl::Tu>({tu}).object;
  check(scalar && mixed && initial && scalar->id == mixed->id && (scalar->type == mixed->type) == integer,
        "the selected pointer composite preserves linkage identity and the written alias reference");

  const auto moved = '\n' + types;
  open(resident, reverse, moved);
  pl::Session cold;
  open(cold, reverse, moved);
  const auto reversed = observe(resident, reverse, moved, 5);
  check(initial && reversed && reversed->signature == initial->signature && reversed->pointee == initial->pointee &&
        reversed == observe(cold, reverse, moved, 5) && object && resident.get<pl::Tu>({tu}).object == object &&
        cold.get<pl::Tu>({tu}).object == object,
        "reversing compatible prototypes and moving the typedef keeps the selected pointee and agrees with cold navigation and emission");

  const auto rejects = [&](const std::string& text, const std::string& includes, unsigned line, unsigned prior_line) {
    open(resident, text, includes);
    const auto& front = resident.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().text == "incompatible declarations of C function" &&
          front.messages.front().where == std::format("{}:{}:12", file, line) &&
          front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
          front.messages.front().notes.front().source->file == file &&
          front.messages.front().notes.front().source->first.line == prior_line &&
          front.messages.front().notes.front().source->first.column == 12 && !resident.get<pl::Tu>({tu}).object,
          "diagnose the later declaration and cite the actual incompatible prior witness");
  };
  auto redirected = types;
  redirected.replace(redirected.find("TaskStatus TaskAlias"), std::string_view{"TaskStatus"}.size(), "OtherStatus");
  rejects(reverse, redirected, 3, 2);
  if (integer) {
    open(resident, forward, redirected);
    const auto changed = function(resident);
    check(changed && scalar && changed->type == scalar->type && resident.get<pl::Tu>({tu}).object == object,
          "an earlier compatible integer pointer bridges the two distinct enum pointees in Clang mode");
  } else {
    rejects(forward, redirected, 4, 3);
  }
  auto signed_enum = types;
  signed_enum.replace(signed_enum.find("= 0"), 3, "= -1");
  rejects(forward, signed_enum, 3, 2);
  rejects(root + alias + "extern int consume(volatile TaskStatus *);\n", types, 3, 2);
  for (const std::string qualifier : {"const ", "volatile ", "const volatile "}) {
    const auto nominal = "extern int consume(" + qualifier + "TaskStatus *);\n";
    const auto builtin = "extern int consume(" + qualifier + "unsigned int *);\n";
    const auto synonym = "extern int consume(" + qualifier + "TaskAlias *const item);\n";
    open(resident, root + nominal + synonym, types);
    check(object && resident.get<pl::Tu>({tu}).object == object,
          "matching qualified aliases remain compatible in every mode");
    for (const auto& pair : {nominal + builtin, builtin + nominal}) {
      if (integer) {
        rejects(root + pair, types, 3, 2);
      } else {
        open(resident, root + pair, types);
        check(object && resident.get<pl::Tu>({tu}).object == object,
              "matched qualification permits an integer and enum pointer pair outside Clang mode");
      }
    }
  }
  // A pair of distinct enums fails before any later integer can affect it.
  const std::string one = "extern int consume(TaskStatus *);\n";
  const std::string two = "extern int consume(OtherStatus *);\n";
  const std::string number = "extern int consume(unsigned int *);\n";
  for (const auto& first : {one, two}) {
    const auto& second = first == one ? two : one;
    rejects(root + first + second + number, types, 3, 2);
    for (const bool integer_first : {false, true}) {
      const auto bridge = root + (integer_first ? number + first : first + number) + second;
      if (integer) {
        open(resident, bridge, types);
        const auto accepted = function(resident);
        check(scalar && accepted && accepted->type == scalar->type && resident.get<pl::Tu>({tu}).object == object,
              "Clang compares the final declaration with the visible integer pointer");
        config.compatibility = ast::Compatibility::spec;
      }
      rejects(bridge, types, 4, integer_first ? 3 : 2);
      if (integer) {
        config.compatibility = mode;
        open(resident, bridge, types);
        check(object && resident.get<pl::Tu>({tu}).object == object,
              "restoring the Clang profile recovers declaration-only emission");
      }
    }
  }
  open(resident, forward, types);
  pl::Session repair_cold;
  open(repair_cold, forward, types);
  check(initial && observe(resident, forward, types, 4) == initial && observe(repair_cold, forward, types, 4) == initial &&
        object && resident.get<pl::Tu>({tu}).object == object && repair_cold.get<pl::Tu>({tu}).object == object,
        "repair restores the composite, typedef locations and declaration-only native output");
}

void enum_pointer_prototype_fences(ast::Compatibility mode) {
  constexpr pl::TuId tu{0};
  constexpr auto file = "/c23-enum-pointer/fences.c";
  const std::string type = "typedef enum { TaskIdle = 0, TaskFailed = 7 } TaskStatus;\n";
  const std::string enumeration = "extern int consume(TaskStatus *);\n";
  const std::string scalar = "extern int consume(unsigned int *);\n";
  const std::string call = "int invoke(void) { return consume(0); }\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &ast::x86_64_linux;
  config.compatibility = mode;
  pl::Session session;
  const auto set = [&](const std::string& text) { session.set_source(tu, file, text, "enum-fences.o", {}, config); };
  const auto rejects = [&](const std::string& text, std::string_view reason, unsigned line, std::size_t column,
                           unsigned prior_line = 0, std::size_t prior_column = 0) {
    set(text);
    const auto& front = session.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 && front.messages.front().text == reason &&
          front.messages.front().where == std::format("{}:{}:{}", file, line, column) &&
          (!prior_line || (front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
            front.messages.front().notes.front().source->file == file &&
            front.messages.front().notes.front().source->first.line == prior_line &&
            front.messages.front().notes.front().source->first.column == prior_column)) && !session.get<pl::Tu>({tu}).object,
          "declaration-only enum pointer support fences function uses and definitions at the written source");
  };
  for (const auto* outside : {"int consume(TaskStatus **);", "TaskStatus *consume(void);",
                              "int install(int (*callback)(TaskStatus *));"}) {
    set(type + outside);
    check(session.get<pl::TuFront>(tu).has_errors() && !session.get<pl::Tu>({tu}).object,
          "a direct enum pointer parameter does not admit deeper pointers, pointer results or callback parameters");
  }
  set(type + scalar + call);
  check(session.get<pl::Tu>({tu}).object.has_value(), "the same null call to the ordinary unsigned pointer emits an object");
  rejects(type + scalar + call + enumeration,
          "unsupported change to a C enum signature after a use of the function",
          4, 12, 3, call.find("consume") + 1);
  set(type + enumeration);
  const auto declarations = session.get<pl::Tu>({tu}).object;
  check(declarations && declarations->symbols.empty(), "the enum-pointer prototype emits an empty object before use");
  rejects(type + enumeration + call, "calls to C functions with a pointer to an enum parameter are unsupported",
          3, call.find("consume") + 1);
  auto nullptr_call = call;
  nullptr_call.replace(nullptr_call.find('0'), 1, "nullptr");
  rejects(type + scalar + enumeration + nullptr_call, "calls to C functions with a pointer to an enum parameter are unsupported",
          4, call.find("consume") + 1);
  const std::string body = "int consume(TaskStatus *status) { return 7; }\n";
  rejects(type + body, "C functions with a pointer to an enum parameter are currently supported only in prototypes",
          2, body.find("TaskStatus") + 1, 1, type.find("TaskStatus") + 1);
  rejects(type + enumeration + "int consume(unsigned int *status) { return 7; }\n",
          "mixed C enum definitions require an int-compatible result and at most one int-compatible parameter", 3, 5, 2, 12);
  // #4852. Even when the visible type is an integer pointer, a written
  // enum pointer in either position keeps the group declaration-only.
  for (const auto& pair : {scalar + enumeration, enumeration + scalar}) {
    rejects(type + pair + call, "calls to C functions with a pointer to an enum parameter are unsupported",
            4, call.find("consume") + 1);
    rejects(type + pair + "int consume(unsigned int *status) { return 7; }\n",
            "mixed C enum definitions require an int-compatible result and at most one int-compatible parameter", 4, 5, 2, 12);
    set(type + pair);
    check(declarations && session.get<pl::Tu>({tu}).object == declarations,
          "removing the definition recovers the mixed prototype object");
  }
  set(type + scalar + call);
  check(session.get<pl::Tu>({tu}).object.has_value(), "removing the enum declaration permits the ordinary call again");
  set(type + enumeration);
  check(declarations && session.get<pl::Tu>({tu}).object == declarations,
        "removing a forbidden use restores declaration-only emission");
}

// #4946. N3096 §§6.2.3, 6.7.2.3 and 6.7.6.3. Only the tag
// can supply either parameter type, even when the typedef is visible.
void enum_parameter_tag_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/enum-parameter/use.c";
  constexpr auto header = "/enum-parameter/tag.h";
  const std::string source =
      "#include \"tag.h\"\n"
      "int inspect(enum State);\n"
      "int inspect(const enum State value) { return value; }\n"
      "int forward(int value) { return inspect(value); }\n";
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  const auto edit = [&](pl::Session& session, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), text);
    session.set_source(c, file, source, "use.o", {}, config);
  };
  const std::string ordinary = "typedef int State;\nenum State { Start = -3 };\n";
  for (const std::string& text : {ordinary, std::string{"typedef int State;\n\nenum State : int;\n"},
                                  std::string{"typedef int State;\nenum State : int { Start = 1 };\n"}, ordinary}) {
    pl::Session cold;
    for (auto* session : {&warm, &cold}) {
      edit(*session, text);
      for (const auto use : {source.find("State"), source.rfind("State")}) {
        const auto site = definition(*session, c, file, use + 2);
        check(site && site->path == header && site->offset == text.rfind("State"),
              "the prototype and definition both point to the current enum tag");
      }
    }
    const auto& object = warm.get<pl::Tu>({c}).object;
    check(object && object == cold.get<pl::Tu>({c}).object,
          "a direct call with a visible enum parameter agrees with a fresh compilation");
    edit(warm, "typedef int State;\nstruct State;\n");
    check(warm.get<pl::TuFront>(c).has_errors() && !warm.get<pl::Tu>({c}).object,
          "a wrong-kind tag invalidates both the declaration and the previous object");
  }
}

// #3852. N3096 §§6.2.7, 6.7/4, 6.7.2.2/12 and 6.7.6.3/14.
// #3870. Adapt cbc26cb15 and 6778098ad to the registered prototype and
// declaration reference tests, varying the component at the source site.
void enum_prototype_source_facts(const ast::Target& target, ast::Compatibility mode, bool result) {
  constexpr pl::TuId tu{0};
  const std::string file = "/c23-enum-prototype/consumer.c";
  const std::string header = "/c23-enum-prototype/api.h";
  const std::string original_header = "typedef enum { clear, active } State;\ntypedef State Reading;\n";
  const std::string changed_header = "typedef enum { clear = -1, active } State;\ntypedef State Reading;\n";
  const std::string scalar_decl = result ? "unsigned int inspect(void);\n" : "int inspect(unsigned int);\n";
  const std::string enum_decl = result ? "Reading inspect(void);\n" : "int inspect(const Reading argument);\n";
  const std::string other_decl = result ? "Other inspect(void);\n" : "int inspect(Other);\n";
  const std::string include = "#include \"api.h\"\n";
  const auto scalar = include + scalar_decl;
  const auto mixed = scalar + enum_decl;
  const auto scalar_col = scalar_decl.find("inspect") + 1;
  const auto enum_col = enum_decl.find("inspect") + 1;
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session resident;
  const auto update_header = [&](const std::string& bytes) {
    resident.db().set<pp::FileContent>(pp::path_id(header), bytes);
  };
  const auto update_source = [&](const std::string& bytes) {
    resident.set_source(tu, file, bytes, "enum-prototype.o", {}, config);
  };
  const auto function = [&]() -> std::optional<pl::Entity> {
    const auto& unit = resident.get<pl::TuUnit>(tu);
    const auto found = std::ranges::find(unit.entities, std::string_view("inspect"), &pl::Entity::name);
    return found == unit.entities.end() ? std::nullopt : std::optional{*found};
  };
  update_header(original_header);
  update_source(scalar);
  const auto before = function();
  const auto object = resident.get<pl::Tu>({tu}).object;

  update_source(mixed);
  const auto after = function();
  const auto trace = resident.get<pl::TuFront>(tu).source_declaration_trace;
  const auto reference = definition(resident, tu, file, mixed.find("Reading"));
  const auto nominal = [&](const pl::Entity& fn) {
    auto& in = resident.interners();
    const auto type = in.canonical(fn.type);
    if (!in.types.is<ast::TFunction>(type)) return false;
    const auto fn_type = in.types.get<ast::TFunction>(type);
    const auto params = in.seqs.elements(fn_type.params);
    if (result)
      return params.empty() && in.types.is<ast::TEnum>(fn_type.ret) && ast::cv_of(fn_type.ret) == ast::Cv::none;
    return params.size() == 1 && in.types.is<ast::TEnum>(params.front()) &&
           ast::cv_of(params.front()) == ast::Cv::none;
  };
  // #4511. N3096 §§6.2.7, 6.7.6.3. The written declaration and
  // navigation survive even when the compatible integer stays visible.
  const bool integer = mode == ast::Compatibility::clang;
  check(before && after && before->id == after->id && (before->type == after->type) == integer &&
        nominal(*after) != integer &&
        reference && reference->path == header && reference->offset == original_header.find("Reading") &&
        trace.contains(std::format("C enum prototype inspect at {}:2:{}", file, scalar_col)) &&
        trace.contains(std::format("C enum prototype inspect at {}:3:{}", file, enum_col)) &&
        trace.contains(std::format("C prototype {} typedef Reading at {}:3:{} declared at {}:2:15",
                                   result ? "result enum" : "enum", file, enum_decl.find("Reading") + 1, header)) &&
        trace.contains("compatible with unsigned int") && object && object->symbols.empty() &&
        resident.get<pl::Tu>({tu}).object == object,
        "an enum adds a typedef reference without replacing the scalar entity");

  update_header(changed_header);
  const auto& failed = resident.get<pl::TuFront>(tu);
  check(failed.has_errors() && failed.messages.size() == 1 && failed.messages.front().source &&
        failed.messages.front().source->first.line == 3 && failed.messages.front().source->first.column == enum_col &&
        failed.messages.front().notes.size() == 1 &&
        failed.messages.front().notes.front().source && failed.messages.front().notes.front().source->first.line == 2 &&
        failed.messages.front().notes.front().source->first.column == scalar_col && !resident.get<pl::Tu>({tu}).object,
        "changing the compatible integer diagnoses the later prototype and cites the earlier declaration");

  update_header(original_header);
  const auto repaired = function();
  check(after && repaired && repaired->id == after->id && repaired->type == after->type &&
        resident.get<pl::Tu>({tu}).object == object && resident.get<pl::TuFront>(tu).source_declaration_trace == trace,
        "restoring the enum restores the published composite");
  update_source(scalar);
  const auto restored = function();
  check(before && restored && restored->id == before->id && restored->type == before->type &&
        resident.get<pl::Tu>({tu}).object == object,
        "removing the enum redeclaration restores the scalar signature and preserves identity");

  // The integer is compatible with either enum but does not make them
  // compatible with one another. A note must identify an actual conflict.
  update_source(include + enum_decl + scalar_decl);
  const auto reversed = function();
  check(reversed && after && nominal(*reversed) != integer && reversed->type == after->type &&
        resident.get<pl::Tu>({tu}).object == object,
        "the visible composite is independent of declaration order");
  update_header(original_header + "typedef enum { idle, busy } Other;\n");
  for (const bool scalar_first : {false, true}) {
    const auto declarations = scalar_first ? scalar_decl + enum_decl : enum_decl + scalar_decl;
    const auto bridge = include + declarations + other_decl;
    update_source(bridge);
    if (integer) {
      const auto accepted = function();
      check(accepted && before && accepted->type == before->type &&
            resident.get<pl::Tu>({tu}).object == object, "Clang keeps the compatible integer across the bridge");
      config.compatibility = ast::Compatibility::spec;
      update_source(bridge);
    }
    const auto& bad = resident.get<pl::TuFront>(tu);
    check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().source &&
          bad.messages.front().source->first.line == 4 &&
          bad.messages.front().source->first.column == other_decl.find("inspect") + 1 &&
          bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
          bad.messages.front().notes.front().source->first.line == (scalar_first ? 3u : 2u) &&
          bad.messages.front().notes.front().source->first.column == enum_col && !resident.get<pl::Tu>({tu}).object,
          "the enum declaration is the incompatible predecessor, even with an intervening integer");
    config.compatibility = ast::Compatibility::clang;
    update_source(bridge);
    const auto restored_bridge = function();
    check(restored_bridge && before && restored_bridge->type == before->type &&
          resident.get<pl::Tu>({tu}).object == object, "restoring Clang mode recovers the integer composite");
    config.compatibility = mode;
  }
}

// #3830. N3096 §§6.7.6.3 and 6.7.8. Adapt the independent tests from 4c634df4b.
void record_prototype_parameter_header(const ast::Target& target, ast::Compatibility mode) {
  constexpr pl::TuId tu{0};
  constexpr auto file = "/c23-record-parameter/consumer.c";
  constexpr auto header = "/c23-record-parameter/api.h";
  constexpr std::string_view root =
      "#include \"api.h\"\n"
      "int consume(Packet);\n"
      "int consume(const View argument);\n";
  const std::string opaque = "typedef struct Packet Packet;\ntypedef Packet View;\n";
  const auto complete = "\n" + opaque + "struct Packet { int value; };\n";
  const auto set_header = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto prepare = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, file, std::string(root), "record-parameter.o", {}, config);
  };
  const auto signature = [&](pl::Session& session) -> std::optional<std::pair<ast::Fp128, ast::Fp128>> {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto function = std::ranges::find(unit.entities, std::string_view("consume"), &pl::Entity::name);
    if (function == unit.entities.end() || !unit.functions.empty()) return std::nullopt;
    auto& in = session.interners();
    const auto type = in.canonical(function->type);
    if (!in.types.is<ast::TFunction>(type)) return std::nullopt;
    const auto& prototype = in.types.get<ast::TFunction>(type);
    const auto params = in.seqs.elements(prototype.params);
    if (prototype.linkage != ast::LangLinkage::c || params.size() != 1 ||
        !in.types.is<ast::TClass>(params.front()) || ast::cv_of(params.front()) != ast::Cv::none)
      return std::nullopt;
    return std::pair{in.entities.fp(function->id), in.types.fp(type)};
  };
  const auto navigation = [&](pl::Session& session, std::string_view spelling) {
    return session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<std::uint32_t>(root.find(spelling))});
  };
  const auto trace = [&](pl::Session& session) { return session.get<pl::TuFront>(tu).source_declaration_trace; };
  const auto object = [&](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };

  pl::Session warm;
  prepare(warm);
  set_header(warm, opaque);
  const auto initial = signature(warm);
  const auto initial_object = object(warm);
  const auto earlier = navigation(warm, "Packet");
  const auto initial_trace = trace(warm);
  check(initial && initial_object && initial_object->symbols.empty() &&
        std::ranges::none_of(initial_object->sections, [](const auto& section) { return !section.relocs.empty(); }) &&
        earlier &&
        earlier->path == header && earlier->offset == opaque.find("Packet;") &&
        initial_trace.contains("C prototype record typedef Packet at /c23-record-parameter/consumer.c:2:13"
                               " declared at /c23-record-parameter/api.h:1:23"),
        "publish the opaque by-value parameter and its header typedef without a native definition");

  set_header(warm, complete);
  pl::Session cold;
  prepare(cold);
  set_header(cold, complete);
  const auto warm_view = navigation(warm, "View");
  const auto cold_view = navigation(cold, "View");
  const auto completed_object = object(warm);
  check(initial && signature(warm) == initial && signature(cold) == initial &&
        warm_view && warm_view->path == header && warm_view->offset == complete.find("View") &&
        cold_view && cold_view->path == warm_view->path && cold_view->offset == warm_view->offset &&
        trace(warm) == trace(cold) && trace(warm).contains("declared at /c23-record-parameter/api.h:3:16") &&
        completed_object && completed_object->symbols.empty() && completed_object == object(cold),
        "completing the header preserves the prototype and moves the alias source site in both lifecycles");

  auto conflict = complete;
  conflict.replace(conflict.find("typedef Packet View;"), sizeof("typedef Packet View;") - 1,
                   "typedef struct Other View;");
  set_header(warm, conflict + "struct Other { int value; };\n");
  const auto& errors = warm.get<pl::TuFront>(tu).messages;
  check(errors.size() == 1 && errors.front().text == "incompatible declarations of C function" &&
        errors.front().source && errors.front().source->first.line == 3 &&
        errors.front().notes.size() == 1 && errors.front().notes.front().source &&
        errors.front().notes.front().source->first.line == 2 && !object(warm),
        "rebinding the alias to an equally sized different record diagnoses both declarations");

  set_header(warm, opaque);
  const auto restored = navigation(warm, "Packet");
  check(initial && signature(warm) == initial && trace(warm) == initial_trace &&
        object(warm) == initial_object && earlier && restored &&
        restored->path == earlier->path && restored->offset == earlier->offset,
        "restoring the header recovers the original signature, source site and object");
}

// #4606. N3096 §§6.2.3, 6.7.2.3 and 6.7.6.3. Navigation follows
// the written tag even when another declaration uses a typedef instead.
void parameter_tag_references(const ast::Target& target, ast::Compatibility mode) {
  constexpr pl::TuId tu{0};
  constexpr auto file = "/tag-param/use.c";
  constexpr auto header = "/tag-param/api.h";
  const std::string opaque = "struct Packet;\ntypedef struct Packet Alias;\n";
  const auto complete = "\n" + opaque + "struct Packet { int value; };\n";
  const std::string other = "struct Packet { int value; };\ntypedef struct Peer { int value; } Alias;\n";
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.compatibility = mode;
  config.target = &target;
  for (bool tag_first : {true, false}) {
    const std::string tag = "int take(const struct Packet item);\n";
    const std::string alias = "int take(Alias);\n";
    const auto root = "#include \"api.h\"\n" + (tag_first ? tag + alias : alias + tag) +
                      "int view(struct Packet *);\n"
                      // #4620. A callback type need not be followed by a direct declaration.
                      "typedef int (*Visit)(struct Packet arg);\n"
                      "typedef int Handler(Alias value);\n"
                      "struct Table { int (*receive)(struct Packet event); };\n";
    const auto install = [&](pl::Session& s) { s.set_source(tu, file, root, "use.o", {}, config); };
    const auto inspect = [&](pl::Session& s, const std::string& layout) {
      const auto& front = s.get<pl::TuFront>(tu);
      const auto& native = s.get<pl::Tu>({tu});
      if (layout == other) {
        if (native.object || front.messages.size() != 1) return false;
        const auto& error = front.messages.front();
        return error.text == "incompatible declarations of C function" && error.source &&
               error.source->first.line == 3 && error.notes.size() == 1 && error.notes.front().source &&
               error.notes.front().source->first.line == 2;
      }
      if (front.has_errors() || !native.object || !native.object->symbols.empty()) return false;
      const auto& trace = front.source_declaration_trace;
      for (const auto& [site, line, column] : std::array{
               std::tuple{"Packet item", tag_first ? 2 : 3, 23}, std::tuple{"Packet *", 4, 17},
               std::tuple{"Packet arg", 5, 29}, std::tuple{"Packet event", 7, 38}}) {
        const auto def = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(root.find(site))});
        if (!def || def->path != header || def->offset != layout.find("Packet;") ||
            !trace.contains(std::format("C parameter struct tag Packet at {}:{}:{} declared at {}:{}:8",
                                        file, line, column, header, layout == opaque ? 1 : 2))) return false;
      }
      for (const auto site : {"Alias)", "Alias value"}) {
        const auto def = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(root.find(site))});
        if (!def || def->path != header || def->offset != layout.find("Alias;")) return false;
      }
      return true;
    };
    pl::Session warm;
    install(warm);
    for (auto text : {&opaque, &complete, &other, &complete, &opaque}) {
      pl::Session cold;
      install(cold);
      for (auto s : {&warm, &cold}) {
        s->db().set<pp::FileContent>(pp::path_id(header), *text);
        check(inspect(*s, *text), "mixed value declarations retain separate tag, pointer and typedef sites");
      }
      check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object &&
            warm.get<pl::TuFront>(tu).source_declaration_trace == cold.get<pl::TuFront>(tu).source_declaration_trace,
            "parameter tag relocation, nominal conflict and repair agree with cold output");
    }
  }
}

// #3818. N3096 §§6.2.7, 6.7.6.3 and 6.7.8. A by-value result
// declaration may precede completion without requiring an ABI lowering.
void record_prototype_result_header(const ast::Target& target, ast::Compatibility mode) {
  constexpr pl::TuId tu{0};
  constexpr auto file = "/c23-record-result/consumer.c";
  constexpr auto header = "/c23-record-result/api.h";
  constexpr std::string_view original = "typedef struct Packet Packet;\n";
  const auto completed = "\n" + std::string(original) + "struct Packet { int identifier; };\n";
  constexpr std::string_view root = "#include \"api.h\"\nPacket read_packet(void);\n";
  const auto set_header = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto prepare = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, file, std::string(root), "record-result.o", {}, config);
  };
  struct Signature {
    ast::EntityId entity;
    ast::QualType type;
    ast::Fp128 group_fingerprint;
    ast::Fp128 type_fingerprint;
    bool operator==(const Signature&) const = default;
  };
  const auto signature = [&](pl::Session& session) -> std::optional<Signature> {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto function = std::ranges::find(unit.entities, std::string_view("read_packet"), &pl::Entity::name);
    if (function == unit.entities.end() || !unit.functions.empty()) return std::nullopt;
    auto& in = session.interners();
    const auto type = in.canonical(function->type);
    if (!in.types.is<ast::TFunction>(type) || !in.types.is<ast::TClass>(in.types.get<ast::TFunction>(type).ret))
      return std::nullopt;
    return Signature{function->id, type, in.entities.fp(function->id), in.types.fp(type)};
  };
  const auto navigation = [&](pl::Session& session) {
    return session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<std::uint32_t>(root.find("Packet"))});
  };
  const auto trace = [](pl::Session& session) { return trace_value(session, c); };

  pl::Session warm;
  prepare(warm);
  set_header(warm, std::string(original));
  const auto initial = signature(warm);
  const auto earlier = navigation(warm);
  const auto first_trace = trace(warm);
  const auto initial_object = warm.get<pl::Tu>({tu}).object;
  check(initial && earlier && earlier->path == header && earlier->offset == original.rfind("Packet") &&
        first_trace.contains("C prototype result record typedef Packet at /c23-record-result/consumer.c:2:1"
                             " declared at /c23-record-result/api.h:1:23") &&
        initial_object && initial_object->symbols.empty() &&
        std::ranges::none_of(initial_object->sections, [](const auto& section) { return !section.relocs.empty(); }),
        "trace the written result alias and navigate to its header typedef while the record is incomplete");

  set_header(warm, completed);
  pl::Session cold;
  prepare(cold);
  set_header(cold, completed);
  const auto later = navigation(warm);
  const auto cold_location = navigation(cold);
  const auto cold_signature = signature(cold);
  const auto complete_object = warm.get<pl::Tu>({tu}).object;
  const auto changed_trace = trace(warm);
  const auto completed_alias = completed.find("Packet;");
  check(initial && signature(warm) == initial && cold_signature &&
        cold_signature->group_fingerprint == initial->group_fingerprint &&
        cold_signature->type_fingerprint == initial->type_fingerprint &&
        later && later->path == header && later->offset == completed_alias &&
        cold_location && cold_location->path == header && cold_location->offset == completed_alias &&
        changed_trace.contains("declared at /c23-record-result/api.h:2:23") && trace(cold) == changed_trace &&
        complete_object && complete_object->symbols.empty() && complete_object == cold.get<pl::Tu>({tu}).object,
        "header completion keeps the same group and relocalizes the typedef in cold and resident results");

  set_header(warm, completed + "int read_packet(void);\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.messages.size() == 1 &&
        bad.messages.front().text == "incompatible declarations of C function" &&
        bad.messages.front().where.ends_with("consumer.c:2:8") && bad.messages.front().notes.size() == 1 &&
        bad.messages.front().notes.front().source && bad.messages.front().notes.front().source->file == header &&
        bad.messages.front().notes.front().source->first.line == 4 &&
        bad.messages.front().notes.front().source->first.column == 5 && !warm.get<pl::Tu>({tu}).object,
        "a conflicting scalar declaration reports both function identifiers and removes the previous object");

  set_header(warm, std::string(original));
  const auto restored = navigation(warm);
  check(initial && signature(warm) == initial && earlier && restored && restored->path == earlier->path &&
        restored->offset == earlier->offset && trace(warm) == first_trace &&
        warm.get<pl::Tu>({tu}).object == initial_object,
        "restoring the forward header restores the same prototype, source sites and empty object");
}

// #3818. N3096 §§6.2.7, 6.7.6.3, 6.7.8. A macro supplying a
// result and parameter shares one invocation site across both roles.
void record_prototype_macro_roles(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/c23-macro-roles/probe.c";
  constexpr auto header = "/c23-macro-roles/variant.h";
  constexpr std::string_view root = "#include \"variant.h\"\nextern DECL;\nLeft visit(struct Node *);\n";
  constexpr std::string_view aliases = "typedef struct Node Left;\ntypedef struct Node Right;\n";
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto prepare = [&](pl::Session& session) {
    session.set_source(c, file, std::string(root), "probe.o", {}, config);
  };
  pl::Session warm;
  prepare(warm);
  using Ids = std::pair<ast::Fp128, ast::Fp128>;
  std::optional<Ids> baseline;
  const auto edit = [&](std::string_view result, std::string_view parameter) {
    const auto macro = std::format("#define DECL {} visit({} *p)\n", result, parameter);
    pl::Session cold;
    prepare(cold);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), std::string(aliases) + macro);
      const auto site = definition(*session, c, file, root.find("DECL"));
      const auto& front = session->get<pl::TuFront>(c);
      const auto object = session->get<pl::Tu>({c}).object;
      if (parameter == "Missing") {
        check(front.has_errors() && !site && !object,
              "an unknown parameter alias withdraws the shared invocation binding and previous object");
        continue;
      }
      const auto direct = definition(*session, c, file, root.find("Left"));
      check(!front.has_errors() && direct && direct->path == header && direct->offset == aliases.find("Left") &&
            (result == parameter ? site && site->path == header && site->offset == aliases.find(result) : !site),
            "only a unique declaration across both roles resolves DECL, independently of the written redeclaration");
      const auto trace = trace_value(*session, c);
      const auto role = [&](std::string_view kind, std::string_view name, std::size_t column) {
        return std::format("C prototype {} typedef {} at {}:2:8 (spelled at {}:3:{}) declared at {}:{}:21",
                           kind, name, file, header, column, header, name == "Left" ? 1 : 2);
      };
      check(trace.contains(role("result record", result, macro.find(result) + 1)) &&
            trace.contains(role("record", parameter, macro.rfind(parameter) + 1)) &&
            trace.contains(std::format("C prototype result record typedef Left at {}:3:1 declared at {}:1:21",
                                       file, header)),
            "the two replacement-list spellings and the independent result use retain distinct trace sites");
      const auto& unit = session->get<pl::TuUnit>(c);
      auto& in = session->interners();
      const auto fn = std::ranges::find(unit.entities, std::string_view("visit"), &pl::Entity::name);
      if (fn == unit.entities.end() || !in.types.is<ast::TFunction>(in.canonical(fn->type))) {
        check(false, "both declarations publish the same visit function");
        continue;
      }
      const auto type = in.canonical(fn->type);
      const auto& prototype = in.types.get<ast::TFunction>(type);
      const auto params = in.seqs.elements(prototype.params);
      const auto node = prototype.ret;
      const Ids ids{in.entities.fp(fn->id), in.types.fp(type)};
      if (!baseline) baseline = ids;
      check(ids == *baseline && in.types.is<ast::TClass>(node) &&
            prototype.linkage == ast::LangLinkage::c && params.size() == 1 &&
            in.types.is<ast::TPointer>(params.front()) && in.types.get<ast::TPointer>(params.front()).pointee == node &&
            std::ranges::count(unit.entities, std::string_view("visit"), &pl::Entity::name) == 1 &&
            unit.functions.empty() && front.shapes.classes.empty() && object && object->symbols.empty() &&
            std::ranges::none_of(object->sections, [](const auto& section) { return !section.relocs.empty(); }),
            "alias edits preserve one incomplete nominal C signature and an empty declaration-only object");
    }
    check(warm.get<pl::Tu>({c}).object == cold.get<pl::Tu>({c}).object &&
          trace_value(warm, c) == trace_value(cold, c), "resident macro edits agree with cold traces and objects");
  };
  edit("Left", "Left");
  edit("Left", "Right");
  edit("Right", "Right");
  edit("Left", "Missing");
  edit("Left", "Left");
}

// #3652. N3096 §§6.2.1, 6.2.3, 6.7.6.3 and 6.7.8.
// Adapt b5468e704 to exercise both kinds of prototype references.
void record_typedef_references(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/c23-record-references/register-prototypes.c";
  constexpr auto header_file = "/c23-record-references/register-types.h";
  constexpr std::string_view root =
      "#include \"register-types.h\"\n\n"
      "int read_register(RegisterAlias const *value);\n"
      "typedef int (*RegisterCallback)(SINGLE_RECORD *);\n"
      "int register_callback(RegisterCallback callback);\n"
      "int split(TWO_RECORDS);\n"
      "int array_reference(int count, int values[count]);\n"
      "int collide(RECORD_AND_BOUND);\n"
      "int same(SAME_RECORD);\n";
  constexpr std::string_view header =
      "typedef struct RegisterNode RegisterAlias;\n"
      "typedef struct StorageNode StorageAlias;\n"
      "#define SINGLE_RECORD RegisterAlias\n"
      "#define TWO_RECORDS RegisterAlias *first, StorageAlias *second\n"
      "#define RECORD_AND_BOUND RegisterAlias *record, int size, int values[size]\n"
      "#define SAME_RECORD RegisterAlias *left, RegisterAlias *right\n";
  const auto set_header = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header_file), std::move(text));
  };
  const auto setup = [&](pl::Session& session, std::string text) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(c, file, std::string(root), "record-references.o", {}, std::move(config));
    set_header(session, std::move(text));
  };
  const auto refers_to = [&](pl::Session& session, std::size_t cursor, std::string_view path, std::size_t at) {
    const auto destination = definition(session, c, file, cursor);
    return destination && destination->path == path && destination->offset == at;
  };
  const auto direct = root.find("RegisterAlias const");
  const auto grouped = root.find("SINGLE_RECORD");
  const auto declared = header.find("RegisterAlias;");
  pl::Session resident;
  setup(resident, std::string(header));
  const auto first = trace_value(resident, c);
  const auto canonical = signature(resident, c, "read_register");
  const auto object = resident.get<pl::Tu>({c}).object;
  check(canonical && object && object->symbols.empty() &&
        first.contains("C prototype record typedef RegisterAlias at /c23-record-references/register-prototypes.c:3:19 "
                       "declared at /c23-record-references/register-types.h:1:29") &&
        first.contains("C prototype record typedef RegisterAlias at /c23-record-references/register-prototypes.c:4:33 "
                       "(spelled at /c23-record-references/register-types.h:3:23) "
                       "declared at /c23-record-references/register-types.h:1:29"),
        "direct and grouped typedef trace records carry the physical use and included declaration");
  check(refers_to(resident, direct + 3, header_file, declared) && refers_to(resident, grouped, header_file, declared) &&
        !definition(resident, c, file, direct + std::string_view{"RegisterAlias"}.size()),
        "navigate inside a written typedef or at its macro site, with no binding after the identifier");
  check(!definition(resident, c, file, root.find("TWO_RECORDS")) &&
        !definition(resident, c, file, root.find("RECORD_AND_BOUND")) &&
        refers_to(resident, root.find("SAME_RECORD"), header_file, declared) &&
        refers_to(resident, root.find("count]") + 2, file, root.find("count,")),
        "multiple distinct targets at one macro anchor suppress navigation while a plain bound still resolves");

  const auto analyzed = resident.db().runs<pl::TuSema>(c);
  const auto moved_header = "\n\n" + std::string(header);
  set_header(resident, moved_header);
  pl::Session cold;
  setup(cold, moved_header);
  const auto updated = trace_value(resident, c);
  check(updated.contains("declared at /c23-record-references/register-types.h:3:29") &&
        refers_to(resident, direct, header_file, declared + 2) &&
        refers_to(resident, grouped, header_file, declared + 2) &&
        refers_to(cold, grouped, header_file, declared + 2) && trace_value(cold, c) == updated &&
        signature(resident, c, "read_register") == canonical &&
        resident.get<pl::Tu>({c}).object == object && cold.get<pl::Tu>({c}).object == object &&
        resident.db().runs<pl::TuSema>(c) == analyzed,
        "moving the included typedef updates both editor sites and agrees with a cold trace and native object");

  set_header(resident, std::string(header));
  check(trace_value(resident, c) == first && refers_to(resident, grouped, header_file, declared),
        "restoring the included declaration restores its original trace and navigation");
}

// #3875, N3096 §§6.2.7, 6.7.6.1 and 6.7.8/3. Adapt c8249be26 across targets and profiles.
void tagless_pointer_result_identity_and_navigation(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/c23-tagless-pointer-result/consumer.c";
  constexpr auto header = "/c23-tagless-pointer-result/batch-api.h";
  const std::string types = "typedef struct { int pending; } Batch;\n"
                            "typedef struct { int pending; } ForeignBatch;\n"
                            "typedef Batch CurrentBatch;\n"
                            "typedef const volatile Batch *BatchView;\n";
  constexpr std::string_view direct = "extern const volatile CurrentBatch *open_batch(void);\n";
  constexpr std::string_view alias = "extern BatchView open_batch(void);\n";
  const auto original = types + std::string(direct) + std::string(alias);
  const auto reversed = '\n' + types + std::string(alias) + std::string(direct);
  const auto set_header = [&](pl::Session& session, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), text);
  };
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(c, file, "#include \"batch-api.h\"\n", "batch.o", {}, config);
  };
  const auto prototype = [&](pl::Session& session) { return signature(session, c, "open_batch"); };
  const auto symbol_free = [&](pl::Session& session) {
    const auto& native = session.get<pl::Tu>({c});
    return native.errors.empty() && native.object && native.object->symbols.empty() &&
        std::ranges::all_of(native.object->sections, [](const auto& section) { return section.relocs.empty(); });
  };
  const auto reference_at = [&](pl::Session& session, std::string_view text, unsigned use_line, unsigned decl_line) {
    const auto target = definition(session, c, header, text.rfind("CurrentBatch") + 2);
    const auto& front = session.get<pl::TuFront>(c);
    return !front.has_errors() && target && target->path == header && target->offset == text.find("CurrentBatch;") &&
        front.source_declaration_trace.contains(std::format(
            "C prototype result record typedef CurrentBatch at {}:{}:23 declared at {}:{}:15",
            header, use_line, header, decl_line));
  };

  pl::Session resident;
  setup(resident);
  set_header(resident, original);
  const auto initial = prototype(resident);
  auto& in = resident.interners();
  if (!initial || !in.types.is<ast::TFunction>(*initial)) {
    check(false, "the two compatible result spellings publish a C function type");
    return;
  }
  const auto function = in.types.get<ast::TFunction>(*initial);
  const auto result = in.canonical(function.ret);
  if (!in.types.is<ast::TPointer>(result)) {
    check(false, "the function result stays a pointer");
    return;
  }
  const auto pointee = in.canonical(ast::pointee_of(in, result));
  check(function.linkage == ast::LangLinkage::c && ast::cv_of(result) == ast::Cv::none &&
        in.types.is<ast::TClass>(pointee) && ast::cv_of(pointee) == ast::Cv::const_volatile &&
        reference_at(resident, original, 5, 3) && symbol_free(resident),
        "the declaration preserves const-volatile record pointee and the written synonym's source without ABI work");

  // #3919. The preformed pointer has its own written result alias (a19a16ead).
  const auto alias_only = types + std::string(alias);
  set_header(resident, alias_only);
  const auto alias_target = definition(resident, c, header, alias_only.rfind("BatchView") + 2);
  const auto& alias_front = resident.get<pl::TuFront>(c);
  check(prototype(resident) == initial && alias_target && alias_target->path == header &&
        alias_target->offset == alias_only.find("BatchView;") &&
        alias_front.source_declaration_trace.contains(std::format(
            "C prototype result record typedef BatchView at {}:5:8 declared at {}:4:31\n", header, header)) &&
        symbol_free(resident), "the preformed result keeps the signature and resolves its own written typedef");
  set_header(resident, reversed);
  pl::Session cold;
  setup(cold);
  set_header(cold, reversed);
  const auto cold_type = prototype(cold);
  check(prototype(resident) == initial && cold_type && in.types.fp(*initial) == cold.interners().types.fp(*cold_type) &&
        reference_at(resident, reversed, 7, 4) && reference_at(cold, reversed, 7, 4) &&
        symbol_free(resident) && symbol_free(cold),
        "reversing the redeclaration order and moving the synonym keeps its canonical type and cold source mapping");

  for (const std::string_view conflict : {"extern const volatile ForeignBatch *open_batch(void);\n",
                                          "extern const CurrentBatch *open_batch(void);\n"}) {
    set_header(resident, types + std::string(alias) + std::string(conflict));
    const auto& front = resident.get<pl::TuFront>(c);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().text == "incompatible declarations of C function" &&
          front.messages.front().where == std::format("{}:6:{}", header, conflict.find("open_batch") + 1) &&
          front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
          front.messages.front().notes.front().source->file == header &&
          front.messages.front().notes.front().source->first.line == 5 &&
          front.messages.front().notes.front().source->first.column == alias.find("open_batch") + 1 &&
          !resident.get<pl::Tu>({c}).object,
          "a distinct tagless record or changed pointee CV conflicts at the function and points to the earlier prototype");
  }
  set_header(resident, original);
  check(prototype(resident) == initial && reference_at(resident, original, 5, 3) && symbol_free(resident),
        "restoring the header restores the original signature, synonym target and empty object");
}

// #3860, N3096 §§6.6/7–8 and 6.7.6.2/1–4. Adapt 6793ff143 and
// cbc26cb15 to follow the physical enum bindings across header edits.
void enum_member_bound_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto root = "/c23-bound/consumer.c";
  constexpr auto header = "/c23-bound/sizes.h";
  const std::string text =
      "#include \"sizes.h\"\nstruct Stage { char before; int slots[Width + Padding - 1]; char after; };\n";
  const std::string initial = "enum { Width = 2, Padding = 3 };\n";
  const std::string changed = "\nenum { Width = 4, Padding = 3 };\n";
  const auto edit = [&](pl::Session& session, const std::string& bytes) {
    session.db().set<pp::FileContent>(pp::path_id(header), bytes);
  };
  const auto install = [&](pl::Session& session, const std::string& bytes) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &target;
    session.set_source(c, root, text, "bound.o", {}, config);
    edit(session, bytes);
  };
  const auto inspect = [&](pl::Session& session, const std::string& bytes, unsigned count, unsigned line) {
    const auto& front = session.get<pl::TuFront>(c);
    if (front.has_errors() || front.shapes.classes.size() != 1) return false;
    const auto& fields = front.shapes.classes.front().fields;
    auto& in = session.interners();
    const auto extent = ast::int_value(in, target, target.size_type, count);
    if (fields.size() != 3 || fields[1] != ast::array_of(in, target, ast::builtin(in, ast::Builtin::int_), extent))
      return false;
    const auto rendered = pl::TuFront::show(front);
    if (rendered.contains("C StaticAssert") || rendered.contains("C enumerator ")) return false;
    for (auto name : {"Width", "Padding"}) {
      const auto use = text.find(name);
      const auto site = definition(session, c, root, use);
      if (!site || site->path != header || site->offset != bytes.find(name) ||
          !rendered.contains(std::format("C member bound enumerator {} at {}:2:{} declared at {}:{}:{}",
                                        name, root, use - text.find('\n'), header, line, initial.find(name) + 1)))
        return false;
    }
    return true;
  };
  pl::Session resident, cold;
  install(resident, initial);
  const auto object = resident.get<pl::Tu>({c}).object;
  check(object && object->symbols.empty() && inspect(resident, initial, 4, 1),
        "the fixed member bound links both uses to the header without inventing assertions");
  edit(resident, changed);
  install(cold, changed);
  check(inspect(resident, changed, 6, 2) && inspect(cold, changed, 6, 2) &&
        resident.get<pl::Tu>({c}).object == object && cold.get<pl::Tu>({c}).object == object,
        "the edited extent and both moved declarations agree with a cold compilation");
  edit(resident, "enum { Width = -2, Padding = 3 };\n");
  const auto& failed = resident.get<pl::TuFront>(c);
  check(failed.has_errors() && failed.messages.size() == 1 && failed.messages.front().source &&
        failed.messages.front().source->file == root && failed.messages.front().source->first.line == 2 &&
        failed.messages.front().source->first.column == 39 && !resident.get<pl::Tu>({c}).object,
        "a zero extent diagnoses the start of the member expression and withdraws the object");
  edit(resident, initial);
  check(inspect(resident, initial, 4, 1) && resident.get<pl::Tu>({c}).object == object,
        "repair restores the array type, both references and the original symbol-free object");
}

// #4828. N3096 §§6.2.1, 6.7.6.3, 6.9.1. Only the outer names
// survive into the function body. Both spellings use the same slot.
void callback_definition_edits(const ast::Target& target, ast::Compatibility mode) {
  const std::string file = "/c23-array-prototype/apply.c";
  const std::string header = "/c23-array-prototype/action.h";
  const std::string direct = "#include \"action.h\"\nint apply(int (*fn)(int x), int x) { return fn(x); }\n";
  const std::string alias = "#include \"action.h\"\nint apply(Action fn, int x) { return fn(x); }\n";
  const std::string valid = "typedef int (*Action)(int); int apply(Action, int);\n";
  const std::string invalid = "typedef int (*Action)(unsigned); int apply(Action, int);\n";
  pl::Session session;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto install = [&](pl::Session& s, const std::string& text, const std::string& declarations) {
    s.set_source(c, file, text, "apply.o", {}, config);
    s.db().set<pp::FileContent>(pp::path_id(header), declarations);
  };
  install(session, alias, valid);
  const auto reference = session.get<pl::Tu>({c}).object;
  const auto type = signature(session, c, "apply");
  for (const auto* declarations : {&valid, &invalid, &valid}) {
    pl::Session cold;
    for (auto* s : {&session, &cold}) {
      install(*s, direct, *declarations);
      const auto& object = s->get<pl::Tu>({c}).object;
      if (declarations == &invalid) {
        const auto& front = s->get<pl::TuFront>(c);
        check(!object && front.has_errors() && !front.messages.empty() && front.messages.front().source &&
              front.messages.front().source->first.line == 2, "a changed signature invalidates the definition");
        continue;
      }
      const auto site = definition(*s, c, file, direct.rfind("fn"));
      const auto actual = signature(*s, c, "apply");
      check(reference && object == reference && type && actual &&
            s->interners().types.fp(*actual) == session.interners().types.fp(*type) &&
            site && site->path == file && site->offset == direct.find("fn"),
            "grouped and typedef callbacks share their type and native object and retain the outer name");
    }
  }

  const auto recover = [&](const std::string& pick, const std::string& match, const std::string& mismatch) {
    install(session, pick, match);
    const auto original = session.get<pl::Tu>({c}).object;
    for (const auto* declarations : {&mismatch, &match}) {
      pl::Session cold;
      for (auto* s : {&session, &cold}) {
        install(*s, pick, *declarations);
        const auto& object = s->get<pl::Tu>({c}).object;
        if (declarations == &match) {
          check(original && original == object, "restoring returned function signature restores the object");
        } else {
          const auto& front = s->get<pl::TuFront>(c);
          check(!object && front.has_errors() && !front.messages.empty() && front.messages.front().source &&
                front.messages.front().source->first.line == 2, "changed callback signature invalidates use");
        }
      }
    }
  };
  // #4836. N3096 §§6.2.7 and 6.5.2.2. The same caller changes
  // between a register and an indirect result solely through the header.
  const std::string reader = "#include \"action.h\"\nint read(int n) { struct R r = make(n); return r.a[0]; }\n";
  const std::string small = "struct R { int a[2]; }; struct R make(int);\n";
  const std::string wide = "struct R { int a[6]; }; struct R make(int);\n";
  const std::string wrong = "struct R { int a[2]; }; struct S { int a[2]; }; struct S make(int);\n";
  recover(reader, small, wrong);
  const auto narrow = session.get<pl::Tu>({c}).object;
  recover(reader, wide, wrong);
  check(narrow != session.get<pl::Tu>({c}).object, "changing the result ABI changes the caller");
  // #4838. N3096 §6.8.6.4. A forwarding return passes its
  // result object to the inner call with the current layout.
  const std::string forward = "#include \"action.h\"\nstruct R relay(int n) { return make(n); }\n";
  recover(forward, small, wrong);
  recover(forward, wide, wrong);
  // #4839. N3096 §6.5.2.2. Every nested call owns a separate
  // prototype. Check the inner argument and recover after excess nesting.
  const std::string declarations = small + "struct R wrap(struct R); int sink(struct R);\n";
  const std::string nested = "#include \"action.h\"\nint read(int n) { return sink(wrap(make(n))); }\n";
  recover(nested, declarations, wrong + "struct R wrap(struct R); int sink(struct R);\n");
  const auto original = session.get<pl::Tu>({c}).object;
  std::string deep = "#include \"action.h\"\nint read(int n) { return sink(";
  for (int i = 0; i < 256; ++i) deep += "wrap(";
  deep += "make(n)" + std::string(256, ')') + "); }\n";
  install(session, deep, declarations);
  check(!session.get<pl::Tu>({c}).object && session.get<pl::TuFront>(c).has_errors(),
        "nested aggregate calls respect the expression depth limit");
  install(session, nested, declarations);
  check(original && session.get<pl::Tu>({c}).object == original,
        "restoring a shallow chain recovers the parameter and result ABI");
  // #4832. N3096 §6.8.6.4. Invalidate function decay at return.
  recover("#include \"action.h\"\nAction pick(void) { return step; }\n",
          "typedef int (*Action)(int); int step(int);\n",
          "typedef int (*Action)(int); int step(long long);\n");
  // #4833. N3096 §6.5.2.2. Only the second call changes arity.
  recover("#include \"action.h\"\nint apply(int x) { return pick()(x); }\n",
          "typedef int (*Action)(int); Action pick(void);\n",
          "typedef int (*Action)(int,int); Action pick(void);\n");
  // #4835. N3096 §§6.5.2.1–2 and 6.7.10. Only the second
  // initializer changes its signature. The array extent is inferred.
  recover("#include \"action.h\"\nint apply(Action fn, int x) { Action a[] = {fn, step}; return a[x++](7); }\n",
          "typedef int (*Action)(int); int step(int);\n",
          "typedef int (*Action)(int); int step(int,int);\n");
  // #4834. N3096 §§6.2.1 and 6.7.10. A pending slot hides the
  // function. YCXX does not support reading its indeterminate value.
  recover("#include \"action.h\"\nint apply(int x) { Action fn = step; return fn(x); }\n",
          "typedef int (*Action)(int); int step(int);\n",
          "typedef int (*Action)(int); int step(int,int);\n");
  const std::string self = "#include \"action.h\"\nint apply(int x) { Action step = step; return step(x); }\n";
  install(session, self, "typedef int (*Action)(int); int step(int);\n");
  check(!session.get<pl::Tu>({c}).object && session.get<pl::TuFront>(c).has_errors(),
        "a pending initializer cannot decay a hidden outer function");
}

// #3652. A grouped callback has its own prototype scope. The macro
// below denotes both a file-scope alias and an earlier parameter.
void grouped_callback_references() {
  const std::string prefix = "typedef struct Device Port;\n#define MIX Port *p, int values[count]\n";
  const std::string mixed = prefix + "typedef int (*Action)(int count, MIX);\n";
  const std::string direct = prefix + "typedef int (*Action)(int count, Port *p, int values[count]);\n";
  pl::Session session;
  inputs(session, mixed);
  check(!session.get<pl::TuFront>(c).has_errors() &&
        !definition(session, c, header_path, mixed.rfind("MIX")),
        "a grouped callback macro with both a record alias and an array bound has no unique target");
  session.db().set<pp::FileContent>(pp::path_id(header_path), direct);
  const auto bound = definition(session, c, header_path, direct.rfind("count"));
  const auto alias = definition(session, c, header_path, direct.rfind("Port"));
  const auto detail = trace_value(session, c);
  check(!session.get<pl::TuFront>(c).has_errors() && bound && bound->path == header_path &&
        bound->offset == direct.find("count", prefix.size()) && alias && alias->path == header_path &&
        alias->offset == direct.find("Port") && detail.contains("[count]") &&
        detail.contains(std::format("bound at {}:3:{} refers to parameter at {}:3:{}", header_path,
                                    direct.rfind("count") - prefix.size() + 1, header_path,
                                    direct.find("count", prefix.size()) - prefix.size() + 1)),
        "the expanded callback spelling exposes independent typedef and local parameter destinations");
  session.db().set<pp::FileContent>(pp::path_id(header_path), mixed);
  check(!session.get<pl::TuFront>(c).has_errors() && !definition(session, c, header_path, mixed.rfind("MIX")),
        "restoring the mixed macro does not retain a stale unique destination");
}

// #3852. A short source can expand quadratically when a function type
// is printed for each use of the same callback typedef.
void enum_prototype_reference_limit() {
  std::string text = "typedef enum { ready } E;\ntypedef int (*Callback)(int";
  for (unsigned i = 1; i < 144; ++i) text += ", int";
  text += ");\nint f(E";
  for (unsigned i = 0; i < 144; ++i) text += ", Callback";
  text += ");\nint final_use(E);\n";
  pl::Session session;
  inputs(session, text);
  const auto rendered = trace_value(session, c);
  check(!session.get<pl::TuFront>(c).has_errors() && rendered.size() <= 65536 &&
        rendered.contains("C prototype trace truncated") && !rendered.contains("C enum prototype final_use at"),
        "expanded callback signatures share the 64 KiB prototype trace limit");
  for (const auto use : {text.find("E", text.find("int f(")), text.rfind("E")}) {
    const auto destination = definition(session, c, header_path, use);
    check(destination && destination->path == header_path && destination->offset == text.find("E;"),
          "enum typedef navigation survives truncation for both the large and the following declaration");
  }
}

// A short macro invocation may expand to a very long typedef name.
// Rendering may stop before the final parameter. Navigation must not.
void record_reference_limit() {
  const std::string alias(1024, 'R');
  std::string text = "typedef struct Entry " + alias + ";\n#define REF " + alias + "\nint visit(";
  for (unsigned i = 0; i < 80; ++i)
    text += std::format("{}REF *item{}", i ? ", " : "", i);
  text += ");\n";
  pl::Session session;
  inputs(session, text);
  const auto rendered = trace_value(session, c);
  const auto destination = definition(session, c, header_path, text.rfind("REF"));
  check(!session.get<pl::TuFront>(c).has_errors() && rendered.size() <= 65536 &&
        rendered.contains("C prototype trace truncated") && destination &&
        destination->path == header_path && destination->offset == text.find(alias),
        "the trace limit bounds repeated typedef spellings without losing the last navigation target");
}

// #4007 and #4019. N3096 §§6.2.1, 6.5.1, 6.5.2.2 and 6.8.6.4.
// Changing a macro can redirect a use even when its value is unchanged.
void body_enumerator_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/enum-body/use.c";
  constexpr auto header = "/enum-body/options.h";
  const std::string text =
      "#include \"options.h\"\nint take(int);\n"
      "int relay(int x) { if (x == Ready) return PICK; return take(Ready); }\n";
  const std::string values = "enum { Fallback = -7, Backup = -7, Ready = 4 };\n";
  const auto initial = values + "#define PICK Fallback\n";
  const auto alternative = values + "#define PICK Backup\n";
  const std::string changed = "enum { Fallback = -7, Backup = -8, Ready = 4 };\n#define PICK Backup\n";
  const auto set_header = [&](pl::Session& session, const std::string& content) {
    session.db().set<pp::FileContent>(pp::path_id(header), content);
  };
  const auto install = [&](pl::Session& session, const std::string& content) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(c, file, text, "use.o", {}, config);
    set_header(session, content);
  };
  const auto inspect = [&](pl::Session& session, std::string_view selected) {
    const auto& front = session.get<pl::TuFront>(c);
    const auto detail = pl::TuFront::show(front);
    const auto refers = [&](std::size_t offset, std::string_view name) {
      const auto site = definition(session, c, file, offset);
      return site && site->path == header && site->offset == values.find(name);
    };
    return !front.has_errors() && refers(text.find("Ready"), "Ready") && refers(text.rfind("Ready"), "Ready") &&
           refers(text.find("PICK"), selected) && !detail.contains("C StaticAssert") &&
           detail.contains("C body enumerator Ready at /enum-body/use.c:3:29 declared at /enum-body/options.h:1:36") &&
           detail.contains("C body enumerator Ready at /enum-body/use.c:3:61 declared at /enum-body/options.h:1:36") &&
           detail.contains(std::format("C body enumerator {} at /enum-body/use.c:3:43 "
                                       "(spelled at /enum-body/options.h:2:14) declared at /enum-body/options.h:1:{}",
                                       selected, values.find(selected) + 1));
  };
  pl::Session warm, cold;
  install(warm, initial);
  const auto object = warm.get<pl::Tu>({c}).object;
  check(object && inspect(warm, "Fallback"), "the guard, argument and expanded early return retain their source sites");
  set_header(warm, alternative);
  check(inspect(warm, "Backup") && warm.get<pl::Tu>({c}).object == object,
        "a macro retargets navigation independently of the equal emitted constant");
  set_header(warm, changed);
  install(cold, changed);
  const auto updated = warm.get<pl::Tu>({c}).object;
  check(updated && updated != object && updated == cold.get<pl::Tu>({c}).object &&
        inspect(warm, "Backup") && inspect(cold, "Backup"),
        "changing the selected enumerator regenerates the same native bytes as a cold build");
  set_header(warm, "enum { Fallback = -7, Backup = -8, Gone = 4 };\n#define PICK Backup\n");
  const auto& failed = warm.get<pl::TuFront>(c);
  check(failed.has_errors() && failed.messages.size() == 1 && failed.messages.front().source &&
        failed.messages.front().source->file == file && failed.messages.front().source->first.line == 3 &&
        failed.messages.front().source->first.column == 29 && !warm.get<pl::Tu>({c}).object,
        "removing the guard's declaration diagnoses its first use and withdraws the previous object");
  set_header(warm, initial);
  check(inspect(warm, "Fallback") && warm.get<pl::Tu>({c}).object == object,
        "restoration recovers the three bindings and original native object");
}

// N3096 §§6.7, 6.7.6.3 and 6.9.1 (#4340). Only the declarator
// containing the star returns a pointer. Definitions follow in reverse order.
void prototype_lists() {
  const auto setup = [](pl::Session& session) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &ast::x86_64_linux;
    session.set_source(c, "/c23-array-prototype/caller.c",
        "#include \"inspect.h\"\n"
        "int inspect(int n, const int *p) { return n + *p; }\n"
        "int *pick(int *p) { return p; }\n"
        "int main(void) { return inspect(delta, pick(&base)); }\n", "caller.o", {}, config);
  };
  const auto edit = [](pl::Session& session, std::string header) {
    session.db().set<pp::FileContent>(pp::path_id(header_path), std::move(header));
  };
  constexpr auto split =
      "int base = 40; int *pick(int *); int inspect(int, const int []); int delta = 2;\n";
  const std::string mixed = "int base = 40, *pick(int *), inspect(int, const int []), delta = 2;\n";
  const std::string repeated = "int *pick(int *), inspect(int, const int *);\n";
  pl::Session warm, cold;
  setup(warm);
  edit(warm, split);
  const auto separate = image(warm);
  const auto adjusted = signature(warm, c);
  edit(warm, mixed + repeated);
  const auto combined = image(warm);
  const auto& unit = warm.get<pl::TuUnit>(c);
  check(unit.entities.size() == 5 && unit.entities[0].name == "base" && unit.entities[1].name == "pick" &&
        unit.entities[2].name == "inspect" && unit.entities[3].name == "delta" && unit.entities[4].name == "main" &&
        unit.variables.size() == 2 && unit.variables[0].entity == unit.entities[0].id &&
        unit.variables[1].entity == unit.entities[3].id && unit.functions.size() == 3 &&
        std::ranges::any_of(unit.functions, [&](const auto& f) { return f.entity == unit.entities[2].id; }) &&
        std::ranges::any_of(unit.functions, [&](const auto& f) { return f.entity == unit.entities[1].id; }),
        "first declarator order survives compatible prototype lists and reverse function definition order");
  setup(cold);
  edit(cold, mixed + repeated);
  check(separate && separate == combined && combined == image(cold) && adjusted && signature(warm, c) == adjusted,
        "mixed and separate declarations preserve the adjusted signature and cold executable");

  const std::string conflict = "int inspect(int, const int *), pick(int *);\n";
  edit(warm, mixed + conflict);
  const auto& front = warm.get<pl::TuFront>(c);
  check(front.has_errors() && front.messages.size() == 1 &&
        front.messages.front().text == "incompatible declarations of C function" &&
        front.messages.front().where.ends_with(std::format("inspect.h:2:{}", conflict.find("pick") + 1)) &&
        front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
        front.messages.front().notes.front().source->first.line == 1 &&
        front.messages.front().notes.front().source->first.column == mixed.find("pick") + 1 && !image(warm),
        "a conflicting result diagnoses the second declarator and notes the original pointer result");
  edit(warm, mixed + repeated);
  check(combined && image(warm) == combined, "restoring the prototype list restores the linked executable");
}

// #3509. The rendered trace is bounded independently of the full
// navigation table. A long function name repeats once per array formal.
void prototype_trace_limits() {
  pl::Session session;
  std::string many = "int " + std::string(1024, 'f') + "(int count";
  for (unsigned i = 0; i < 80; ++i) many += std::format(", int a{}[count]", i);
  many += ");\n";
  inputs(session, many);
  const auto rendered = trace_value(session, c);
  check(!session.get<pl::TuFront>(c).has_errors() && rendered.size() <= 65536 &&
        rendered.contains("C prototype trace truncated"),
        "repeated function names cannot amplify prototype trace output past 64 KiB");
  const auto final_bound = definition(session, c, header_path, many.rfind("count"));
  check(final_bound && final_bound->path == header_path && final_bound->offset == many.find("count"),
        "navigation reaches the last bound even when its trace line is omitted");

  // N3096 §5.1.1.2 phase 2. The physical identifier extends past
  // its logical spelling length, stopping just before the bracket.
  for (const auto splice : {"\\\n", "\\\r\n"}) {
    const std::string text = std::string("int inspect(int count, const int values[co") + splice + "unt]);\n";
    session.db().set<pp::FileContent>(pp::path_id(header_path), text);
    const auto end = text.find(']');
    const auto last = definition(session, c, header_path, end - 1);
    check(!session.get<pl::TuFront>(c).has_errors() && last && last->path == header_path &&
          last->offset == text.find("count") && !definition(session, c, header_path, end),
          "a spliced bound navigates on the final letter and excludes the following bracket");
  }
}

// #4538. N3096 §§6.2.7, 6.5.1.1, 6.5.4 and 6.7.2.2.
// A signedness-only edit changes the selected arm without moving the tag.
void enum_cast_selection(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/casts/use.c";
  constexpr auto header = "/casts/mode.h";
  const std::string source =
      "#include \"mode.h\"\n"
      "int choose(void) { return _Generic((const enum Mode)0, int: 17, unsigned int: 23); }\n";
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  warm.set_source(c, file, source, "use.o", {}, config);
  const auto edit = [&](const std::string& text, bool valid) {
    pl::Session cold;
    cold.set_source(c, file, source, "use.o", {}, config);
    for (auto* s : {&warm, &cold}) {
      s->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = s->get<pl::TuFront>(c);
      if (valid) {
        const auto where = definition(*s, c, file, source.find("Mode"));
        check(!front.has_errors() && s->get<pl::Tu>({c}).object && where &&
              where->offset == text.find("Mode"), "the controlling cast retains the visible tag reference");
      } else {
        check(front.has_errors() && !s->get<pl::Tu>({c}).object && !front.messages.empty() &&
              front.messages.front().offset == source.find("Mode"), "a removed enum invalidates the cast");
      }
    }
    const auto obj = warm.get<pl::Tu>({c}).object;
    check(obj == cold.get<pl::Tu>({c}).object, "cold and resident generic selections agree");
    return obj;
  };
  const std::string initial = "enum Mode { low =  1, high = 7 };\n";
  const auto before = edit(initial, true);
  const auto after = edit("enum Mode { low = -1, high = 7 };\n", true);
  check(before && after && before != after, "changing the compatible integer changes emitted code");
  edit("enum Other { low = 1, high = 7 };\n", false);
  check(before == edit(initial, true), "restoring the tag recovers the original selection");
}

// #4855. N3096 §§6.2.1, 6.6, 6.7.2.2, 6.7.6.2–3. Adjustment drops
// the bound from the type, but each name still has a declaration site.
void enum_parameter_bound_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/enum-formal/input.c";
  constexpr auto header = "/enum-formal/counts.h";
  const std::string prefix = "#include \"counts.h\"\nstruct Node { int value; };\n";
  const auto pointers = prefix + "int inspect(const int *, const struct Node *);\n";
  const auto arrays = prefix + "int inspect(const int values[Width], const struct Node nodes[(Extra + Width)]);\n";
  const std::string initial = "enum { Width = 2 };\nenum Size : int { Extra = 3 };\n";
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto install = [&](pl::Session& s, const std::string& source, const std::string& contents) {
    s.set_source(c, file, source, "bound.o", {}, config);
    s.db().set<pp::FileContent>(pp::path_id(header), contents);
  };
  pl::Session resident;
  install(resident, pointers, initial);
  // QualType IDs belong to a session. Compare canonical fingerprints
  // across interners, including the independently parsed cold prototype.
  const auto fingerprint = [&](pl::Session& session) {
    return signature(session, c).transform([&](auto type) { return session.interners().types.fp(type); });
  };
  const auto expected = fingerprint(resident);
  const auto object = resident.get<pl::Tu>({c}).object;
  const auto check_edit = [&](const std::string& contents) {
    pl::Session cold;
    for (auto* session : {&resident, &cold}) {
      install(*session, arrays, contents);
      check(expected && fingerprint(*session) == expected && object && object->symbols.empty() &&
            session->get<pl::Tu>({c}).object == object,
            "enumerator bounds on scalar and structure parameters adjust to their pointer prototypes");
      for (const auto& [use, name] : {std::pair{arrays.find("Width"), "Width"}, std::pair{arrays.find("Extra"), "Extra"},
                                      std::pair{arrays.rfind("Width"), "Width"}}) {
        const auto site = definition(*session, c, file, use);
        check(site && site->path == header && site->offset == contents.find(name),
              "each enumerator in the bound navigates to its visible declaration");
      }
    }
    check(resident.get<pl::TuFront>(c).source_declaration_trace == cold.get<pl::TuFront>(c).source_declaration_trace,
          "cold and resident prototype traces agree after editing the header");
  };
  check_edit(initial);
  check_edit("\nenum { Width = 4 };\nenum Size : int { Extra = 2 };\n");
  const auto reject = [&](const std::string& source, const std::string& contents, std::size_t at,
                          std::string_view reason) {
    install(resident, source, contents);
    const auto& front = resident.get<pl::TuFront>(c);
    check(front.has_errors() && front.messages.size() == 1 && front.messages.front().text == reason &&
          front.messages.front().offset == at && !resident.get<pl::Tu>({c}).object,
          "the failing bound has its own diagnostic and withdraws the old object");
  };
  constexpr auto nonpositive = "C array parameter bound must be positive";
  reject(arrays, "enum { Width = 0 };\nenum Size : int { Extra = 3 };\n", arrays.find("Width"), nonpositive);
  reject(arrays, "enum { Width = 2 };\nenum Size : int { Extra = -3 };\n", arrays.find("(Extra"), nonpositive);
  constexpr auto unknown = "C array bound must name an earlier parameter in this prototype";
  reject(arrays, "enum Size : int { Extra = 3 };\n", arrays.find("Width"), unknown);
  check_edit(initial);

  const auto shadow = prefix + "int inspect(int Width, int values[Width]);\n";
  install(resident, shadow, initial);
  const auto bound = definition(resident, c, file, shadow.rfind("Width"));
  check(bound && bound->path == file && bound->offset == shadow.find("Width") &&
        resident.get<pl::Tu>({c}).object == object, "an earlier parameter hides the header enumerator");
  const auto hidden = prefix + "int inspect(int Width, struct Node nodes[Width]);\n";
  reject(hidden, initial, hidden.rfind("Width"), "unsupported C prototype array bound or qualifier");
  const auto grouped = prefix + "int inspect(int Width, struct Node nodes[(Width)]);\n";
  reject(grouped, initial, grouped.find("(Width)"), "unsupported C prototype array bound or qualifier");
  const auto later = prefix + "int inspect(int values[Count], int Count);\n";
  reject(later, initial, later.find("Count"), unknown);
  check_edit(initial);
}

// #4853. N3096 §§6.2.7, 6.7.3, 6.7.6.2 and 6.7.6.3.
// Compare an adjusted declaration with the pointer spelling in the same session.
void record_array_prototype_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/record-array/use.c";
  constexpr auto header = "/record-array/sample.h";
  const std::string complete = "struct Sample { int key; };\ntypedef struct Sample Reading;\n";
  const std::string root = "#include \"sample.h\"\n";
  const std::string pointer = root + "int inspect(const struct Sample *);\n";
  const auto array = [&](std::string_view bound) {
    return root + "int inspect(const struct Sample values[" + std::string(bound) + "]);\n"
                  "int inspect(const Reading []);\n";
  };
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto install = [&](pl::Session& s, const std::string& text, const std::string& declarations) {
    s.set_source(c, file, text, "array.o", {}, config);
    s.db().set<pp::FileContent>(pp::path_id(header), declarations);
  };
  pl::Session warm;
  install(warm, pointer, complete);
  const auto expected = signature(warm, c);
  const auto adjusted = [&](pl::Session& s) -> std::optional<ast::Fp128> {
    const auto type = signature(s, c);
    auto& in = s.interners();
    if (!type || !in.types.is<ast::TFunction>(*type)) return std::nullopt;
    const auto function = in.types.get<ast::TFunction>(*type);
    const auto params = in.seqs.elements(function.params);
    if (params.size() != 1 || !ast::is_pointer(in, params.front()) ||
        ast::cv_of(params.front()) != ast::Cv::none) return std::nullopt;
    const auto element = in.canonical(ast::pointee_of(in, params.front()));
    if (!in.types.is<ast::TClass>(element) || ast::cv_of(element) != ast::Cv::const_) return std::nullopt;
    return in.types.fp(*type);
  };
  const auto valid = [&](std::string_view bound, const std::string& declarations) {
    const auto text = array(bound);
    pl::Session cold;
    for (auto* s : {&warm, &cold}) {
      install(*s, text, declarations);
      const auto& front = s->get<pl::TuFront>(c);
      const auto& native = s->get<pl::Tu>({c});
      const auto tag = definition(*s, c, file, text.find("Sample"));
      const auto alias = definition(*s, c, file, text.find("Reading"));
      const auto& trace = front.source_declaration_trace;
      check(!front.has_errors() && native.object && native.object->symbols.empty() &&
            std::ranges::none_of(native.object->sections, [](const auto& section) { return !section.relocs.empty(); }) &&
            tag && tag->path == header && tag->offset == declarations.find("Sample") &&
            alias && alias->path == header && alias->offset == declarations.find("Reading") &&
            trace.contains(std::format("C prototype inspect [{}] at {}:2:", bound, file)) &&
            trace.contains(std::format("C prototype inspect [] at {}:3:", file)),
            "both array spellings retain their own sites and emit no symbols or references");
    }
    check(expected && signature(warm, c) == expected && adjusted(warm) && adjusted(warm) == adjusted(cold) &&
          warm.get<pl::TuFront>(c).source_declaration_trace == cold.get<pl::TuFront>(c).source_declaration_trace &&
          warm.get<pl::Tu>({c}).object == cold.get<pl::Tu>({c}).object,
          "changing the written bound preserves the pointer signature and agrees with a cold build");
  };
  const auto invalid = [&](const std::string& text, const std::string& declarations, std::size_t site) {
    pl::Session cold;
    for (auto* s : {&warm, &cold}) {
      install(*s, text, declarations);
      const auto& front = s->get<pl::TuFront>(c);
      check(front.has_errors() && !front.messages.empty() && !s->get<pl::Tu>({c}).object &&
            (site == std::string::npos ? front.messages.front().source && front.messages.front().source->first.line == 2
                                      : front.messages.front().offset == site),
            "an invalid array declaration withdraws the previous object at the offending source site");
    }
  };
  valid("2", complete);
  valid("19", "\n" + complete);
  valid("", complete);
  const auto zero = array("0");
  invalid(zero, complete, zero.find('0'));
  invalid(array("2"), "struct Sample;\ntypedef struct Sample Reading;\n", std::string::npos);
  const auto conflict = pointer + "int inspect(Reading values[2]);\n";
  invalid(conflict, complete, conflict.rfind("inspect"));

  // N3096 6.7.2.1/3. Even an omitted bound must check the element
  // before adjustment. An ordinary pointer to this type remains legal.
  const std::string flexible = "struct Sample { int key; char data[]; };\ntypedef struct Sample Reading;\n";
  install(warm, pointer, flexible);
  check(warm.get<pl::Tu>({c}).object.has_value(), "a pointer to a structure with a flexible member is permitted");
  const auto omitted = root + "int inspect(const Reading values[]);\n";
  invalid(omitted, flexible, omitted.find('['));

  // These declarations are valid C. #4853 covers fixed or omitted
  // bounds on prototypes only, so check the current implementation
  // limits separately from the language constraint cases.
  const auto unsupported = [&](const std::string& text, std::size_t at, std::string_view reason) {
    pl::Session cold;
    for (auto* session : {&warm, &cold}) {
      install(*session, text, complete);
      const auto& front = session->get<pl::TuFront>(c);
      check(front.has_errors() && front.messages.size() == 1 && front.messages.front().offset == at &&
            front.messages.front().text == reason && !session->get<pl::Tu>({c}).object,
            "the unsupported record array form fails at its own declarator in both sessions");
    }
  };
  for (const auto* formal : {"const struct Sample values[2]", "const Reading values[]"}) {
    const auto body = root + "int inspect(" + formal + ") { return 7; }\n";
    unsupported(body, body.find('['), "unsupported array parameter in C function definition");
  }
  for (const auto* formal : {"int count, struct Sample values[count]", "Reading values[*]"}) {
    const auto variable = root + "int inspect(" + formal + ");\n";
    unsupported(variable, variable.find('[') + 1, "unsupported C prototype array bound or qualifier");
  }
  valid("2", complete);
}

// #4851. N3096 §§6.5.1.1, 6.5.2.3 and 6.5.3.2. The address is unevaluated.
// A change to the pointee qualification selects a different integer.
void enum_member_address_selection(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/enum-member/use.c";
  constexpr auto header = "/enum-member/entry.h";
  const std::string source =
      "#include \"entry.h\"\n"
      "int choose(void) { return _Generic(&((struct Entry *)0)->state, "
      "const enum Mode *: 17, volatile enum Mode *: 23); }\n";
  const std::string prefix = "enum Mode { idle, busy };\nstruct Entry { int key; ";
  const auto initial = prefix + "const enum Mode state; };\n";
  const auto changed = prefix + "volatile enum Mode state; };\n";
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  warm.set_source(c, file, source, "use.o", {}, config);
  const auto edit = [&](const std::string& text, bool valid) {
    pl::Session cold;
    cold.set_source(c, file, source, "use.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(c);
      if (!valid) {
        check(front.has_errors() && !front.messages.empty() &&
              front.messages.front().offset == source.find("state") && !session->get<pl::Tu>({c}).object,
              "deleting the member diagnoses the controller and withdraws the object");
        continue;
      }
      const auto field_type = text.rfind("Mode");
      const auto site = definition(*session, c, header, field_type);
      const auto& trace = front.source_declaration_trace;
      check(!front.has_errors() && session->get<pl::Tu>({c}).object && site &&
            site->path == header && site->offset == text.find("Mode") &&
            trace.contains(std::format("C enum tag Mode at {}:2:{} declared at {}:1:6",
                                       header, field_type - text.find('\n'), header)),
            "the edited member type navigates to the enum declaration at the current source location");
      for (const auto use : {source.find("Mode"), source.rfind("Mode")}) {
        const auto tag = definition(*session, c, file, use);
        check(tag && tag->path == header && tag->offset == text.find("Mode"),
              "both pointer associations retain the header tag even when unselected");
      }
    }
    const auto obj = warm.get<pl::Tu>({c}).object;
    check(obj == cold.get<pl::Tu>({c}).object &&
          warm.get<pl::TuFront>(c).source_declaration_trace == cold.get<pl::TuFront>(c).source_declaration_trace,
          "resident member selection, trace and native object agree with a fresh session");
    return obj;
  };
  const auto before = edit(initial, true);
  const auto after = edit(changed, true);
  check(before && after && before != after, "changing const to volatile selects the other association");
  edit(prefix + "};\n", false);
  check(before == edit(initial, true), "restoring the member restores the original selected expression");
}

// #4849, N3096 §§5.1.2.3, 6.3.2.1, 6.5.2.4 and 6.7.3.
// Observe the accesses before optimization and after shared native lowering.
// The single slot has no parameters or temporary locals to confuse the count.
void volatile_local_accesses(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  const auto put = [&](pl::Session& s, pl::TuId tu, std::string_view qualifier) {
    pp::Config config;
    const bool is_c = tu == c;
    config.target = &target;
    config.compatibility = mode;
    config.standard = is_c ? lex::SourceStandard::c23 : lex::SourceStandard::cxx26;
    s.set_source(tu, is_c ? "/access/probe.c" : "/access/control.cpp",
        std::format("{}long long probe(void) {{ {}long long n = 4294967298LL; n = n + 7; return n++; }}\n",
                    is_c ? "" : "extern \"C\" ", qualifier),
        is_c ? "probe.o" : "control.o", {}, config);
  };
  const auto inspect = [](pl::Session& s, pl::TuId tu, bool expected) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const pl::FnKey key{tu, unit.functions.front().entity};
    const auto accesses = [expected](const auto& graph) {
      using Op = decltype(graph.nodes.front().op);
      std::string sequence;
      std::optional<ir::ValueId> old;
      bool returned = false;
      for (ast::u32 i = 0; i < graph.nodes.size(); ++i) {
        const auto id = ir::NodeId(i);
        const auto& node = graph.node(id);
        const auto args = graph.operands_of(id);
        if (node.op == Op::load || node.op == Op::store) {
          if (((node.flags & ir::bit(ir::Flag::volatile_)) != 0) != expected) return false;
          const bool load = node.op == Op::load;
          sequence += load ? 'L' : 'S';
          if constexpr (std::same_as<Op, l2::Op>) {
            const auto value = load ? graph.result(id) : args.back();
            if (graph.type(value) != l2::Type::i64) return false;
            if (load) old = value;
          }
        }
        if constexpr (std::same_as<Op, l2::Op>) {
          if (node.op == Op::ret)
            returned = args.size() == 2 && old && args.back() == *old;
        }
      }
      // Initializer, read and assignment, then read and postfix write.
      return sequence == "SLSLS" && (!std::same_as<Op, l2::Op> || returned);
    };
    const auto& generated = s.get<pl::FunctionIr>(key);
    if (!generated.body || !ir::verify(*generated.body) || !accesses(*generated.body)) return false;
    const auto& lowered = s.get<pl::Lower>(key);
    return lowered.body && l2::verify(lowered.body->f) && accesses(lowered.body->f) &&
           s.get<pl::Tu>({tu}).object.has_value();
  };
  pl::Session warm, cold;
  put(warm, c, "");
  put(warm, cpp, "");
  check(inspect(warm, c, false) && inspect(warm, cpp, false),
        "plain C and C++ locals use the same unflagged access sequence");
  put(warm, c, "volatile ");
  put(cold, c, "volatile ");
  check(inspect(warm, c, true) && inspect(cold, c, true) &&
        warm.get<pl::Tu>({c}).object == cold.get<pl::Tu>({c}).object,
        "volatile qualification changes all five accesses and preserves the old 64-bit postfix value");
  put(warm, c, "const volatile ");
  check(warm.get<pl::TuFront>(c).has_errors() && !warm.get<pl::Tu>({c}).object,
        "const volatile assignment cannot reuse a writable object's output");
  put(warm, c, "volatile ");
  check(inspect(warm, c, true) && inspect(warm, cpp, false) &&
        warm.get<pl::Tu>({c}).object == cold.get<pl::Tu>({c}).object,
        "repair recovers the cold volatile object and leaves the C++ control unflagged");
}

}  // namespace

int main() {
  prototype_lists();
  gnu_const_prototype_trace();
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    gnu_malloc_prototype_trace(*target);
    gnu_warn_unused_result_prototype_trace(*target);
    gnu_noreturn_prototype_trace(*target);
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      volatile_local_accesses(*target, mode);
      enum_cast_selection(*target, mode);
      enum_parameter_bound_edits(*target, mode);
      record_array_prototype_edits(*target, mode);
      enum_member_address_selection(*target, mode);
      enum_typedef_record_members(*target, mode);
      tagless_pointer_result_identity_and_navigation(*target, mode);
    }
  }
  prototype_trace_limits();
  const std::string named = "int inspect(int count, const int values[count]);\n";
  const std::string star = "int inspect(int count, const int values[*]);\n";
  const std::string omitted = "int inspect(int count, const int values[]);\n";
  const std::string macro = "#define BOUND count\nint inspect(int count, const int values[BOUND]);\n";
  pl::Session resident;
  inputs(resident, named);
  const auto adjusted = signature(resident, c);
  check(adjusted && adjusted == signature(resident, cpp),
        "C array and C++ extern-C pointer spellings share the same type in one interner");
  const auto before = image(resident);
  const auto& object = resident.get<pl::Tu>({c}).object;
  check(before && object && object->symbols.size() == 1 && object->symbols.front().name_view() == "main",
        "prototype-only bounds emit no extra symbols and the ordinary body links");
  const pl::Codegen::Key main_code{{c, resident.get<pl::TuUnit>(c).main}};
  const auto code_runs = resident.db().runs<pl::Codegen>(main_code);
  check(code_runs > 0, "the initial native build populates the main code generation cell");
  const auto named_trace = trace_value(resident, c);
  check(named_trace.contains("C prototype inspect [count] at /c23-array-prototype/inspect.h:1:40") &&
        named_trace.contains("bound at /c23-array-prototype/inspect.h:1:41 refers to parameter at /c23-array-prototype/inspect.h:1:17") &&
        !trace_value(resident, cpp).contains("C prototype"), "the named prototype bound and reference are placed in the included header");
  const auto named_target = definition(resident, c, header_path, named.rfind("count") + 2);
  check(named_target && named_target->path == header_path && named_target->offset == named.find("count"),
        "the LSP definition query points into the earlier parameter in the same prototype");

  constexpr pl::TuId other{2};
  constexpr auto other_path = "/c23-array-prototype/other.c";
  const std::string other_text = "int inspect(int    count, const int values[count]);\n";
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &ast::x86_64_linux;
  resident.set_source(other, other_path, other_text, "other.o", {}, config);
  const auto other_target = definition(resident, other, other_path, other_text.rfind("count"));
  check(other_target && other_target->path == other_path && other_target->offset == other_text.find("count"),
        "the same function and parameter names in another TU retain independent locations");

  const std::string repeated = named + "int inspect(int    count, const int values[const count]);\n";
  resident.set_source(other, other_path, repeated, "other.o", {}, config);
  const auto local = definition(resident, other, other_path, repeated.rfind("count"));
  const auto earlier = definition(resident, other, other_path, named.rfind("count"));
  check(local && local->path == other_path && local->offset == repeated.find("count", named.size()) &&
        earlier && earlier->path == other_path && earlier->offset == named.find("count") &&
        trace_value(resident, other).contains("C prototype inspect [const count]") &&
        signature(resident, other) == adjusted,
        "each compatible prototype has its own bound scope even after bracket qualification");
  const std::string missing = named + "int inspect(int length, const int values[count]);\n";
  resident.set_source(other, other_path, missing, "other.o", {}, config);
  check(resident.get<pl::TuFront>(other).has_errors() && !definition(resident, other, other_path, missing.rfind("count")),
        "a renamed formal cannot resolve a stale bound through the preceding declaration");
  resident.set_source(other, other_path, repeated, "other.o", {}, config);
  const auto repaired = definition(resident, other, other_path, repeated.rfind("count"));
  check(repaired && local && repaired->offset == local->offset && repaired->path == other_path,
        "repair resolves the current prototype's own formal again");

  resident.db().set<pp::FileContent>(pp::path_id(header_path), star);
  const auto after = image(resident);
  check(adjusted && signature(resident, c) == adjusted && before && after == before,
        "editing a named bound to star preserves the type and emits identical machine code");
  const auto star_trace = trace_value(resident, c);
  check(star_trace.contains("C prototype inspect [*]") && !star_trace.contains("refers to parameter") &&
        !definition(resident, c, header_path, star.find('*')), "a star has a trace location and no name binding");
  pl::Session cold;
  inputs(cold, star);
  check(after && image(cold) == after && trace_value(cold, c) == star_trace,
        "cold and resident output and placed traces match after editing the array prototype");

  resident.db().set<pp::FileContent>(pp::path_id(header_path), omitted);
  const auto no_bound = trace_value(resident, c);
  check(no_bound.contains("C prototype inspect []") && !no_bound.contains("bound at") &&
        signature(resident, c) == adjusted && image(resident) == before,
        "the omitted bound has its own trace spelling without changing the adjusted type or image");
  resident.db().set<pp::FileContent>(pp::path_id(header_path), macro);
  const auto macro_trace = trace_value(resident, c);
  const auto macro_target = definition(resident, c, header_path, macro.rfind("BOUND"));
  check(macro_trace.contains("C prototype inspect [count]") &&
        macro_trace.contains("bound at /c23-array-prototype/inspect.h:2:41 (spelled at /c23-array-prototype/inspect.h:1:15)") &&
        macro_target && macro_target->path == header_path && macro_target->offset == macro.rfind("int count") + 4 &&
        signature(resident, c) == adjusted && image(resident) == before &&
        resident.db().runs<pl::Codegen>(main_code) == code_runs,
        "the macro's expansion and spelling are distinct and native code is reused across all spelling edits");
  const auto sema_runs = resident.db().runs<pl::TuSema>(c);
  const std::string moved_macro = '\n' + macro;
  resident.db().set<pp::FileContent>(pp::path_id(header_path), moved_macro);
  const auto moved = trace_value(resident, c);
  const auto moved_target = definition(resident, c, header_path, moved_macro.rfind("BOUND"));
  check(moved.contains("bound at /c23-array-prototype/inspect.h:3:41 (spelled at /c23-array-prototype/inspect.h:2:15)") &&
        moved_target && macro_target && moved_target->offset == macro_target->offset + 1 &&
        image(resident) == before && resident.db().runs<pl::TuSema>(c) == sema_runs,
        "a location-only header edit refreshes trace and navigation without rerunning semantic analysis");

  const std::string suffix = "#define LIMIT [count]\nint inspect(int count, const int values LIMIT);\n";
  resident.db().set<pp::FileContent>(pp::path_id(header_path), suffix);
  const auto target = definition(resident, c, header_path, suffix.rfind("LIMIT"));
  pl::Session suffix_cold;
  inputs(suffix_cold, suffix);
  const auto placed = trace_value(resident, c);
  check(target && target->path == header_path && target->offset == suffix.rfind("count") &&
        placed.contains("C prototype inspect [count]") && trace_value(suffix_cold, c) == placed &&
        image(resident) == before && image(suffix_cold) == before &&
        resident.db().runs<pl::Codegen>(main_code) == code_runs && signature(resident, cpp) == adjusted,
        "an unambiguous macro supplying both brackets navigates to its formal and matches a cold trace");

  resident.db().set<pp::FileContent>(pp::path_id(header_path), "int inspect(int count, int values[*]);\n");
  const auto& incompatible = resident.get<pl::TuFront>(c);
  check(incompatible.has_errors() && incompatible.messages.size() == 1 &&
        incompatible.messages.front().text == "incompatible declarations of C function" &&
        !image(resident), "a changed element qualifier conflicts with the compatible pointer redeclaration");
  resident.db().set<pp::FileContent>(pp::path_id(header_path), named);
  check(before && image(resident) == before && trace_value(resident, c) == named_trace,
        "repair restores the original executable and trace attribution");
  // N3096 §6.7.6.3. Exercise adjustment on a definition through native
  // emission, with the existing pointer consumer and a local address argument.
  const auto define = [](pl::Session& session, std::string_view parameter) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &ast::x86_64_linux;
    session.set_source(c, "/c23-array-prototype/caller.c",
        std::format("#include \"inspect.h\"\nint inspect(int count, const int {}) {{ return *values; }}\n"
                    "int main(void) {{ int x = 47; return inspect(1, &x); }}\n", parameter), "caller.o", {}, config);
  };
  define(resident, "*values");
  const auto pointer_image = image(resident);
  const auto pointer_trace = trace_value(resident, c);
  define(resident, "values[]");
  const auto array_image = image(resident);
  check(pointer_image && array_image && adjusted && signature(resident, c) == adjusted,
        "pointer and omitted-bound definitions both link and retain the shared signature");
  pl::Session fresh;
  inputs(fresh, named);
  define(fresh, "values[]");
  const auto array_trace = trace_value(resident, c);
  constexpr auto definition_site = "C prototype inspect [] at /c23-array-prototype/caller.c:2:40";
  check(array_image && image(fresh) == array_image && array_trace == trace_value(fresh, c) &&
        array_trace.contains(definition_site) && !pointer_trace.contains(definition_site) &&
        array_trace.contains("C prototype inspect [count] at /c23-array-prototype/inspect.h:1:40"),
        "the array definition adds its own bracket site while preserving the header prototype and cold image");
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      callback_definition_edits(*target, mode);
      enum_pointer_prototype_source_facts(*target, mode);
      if (target == &ast::x86_64_linux) enum_pointer_prototype_fences(mode);
      enum_parameter_tag_edits(*target, mode);
      enum_prototype_source_facts(*target, mode, false);
      enum_prototype_source_facts(*target, mode, true);
      record_typedef_references(*target, mode);
      record_prototype_result_header(*target, mode);
      record_prototype_macro_roles(*target, mode);
      record_prototype_parameter_header(*target, mode);
      parameter_tag_references(*target, mode);
      enum_tag_record_members(*target, mode);
      enum_member_bound_edits(*target, mode);
      body_enumerator_edits(*target, mode);
    }
  grouped_callback_references();
  enum_prototype_reference_limit();
  record_reference_limit();
  return ycxx::unit::result("pipeline.c23_array_prototype");
}
