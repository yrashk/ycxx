import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.lex;
import ycxx.obj;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.trace;
import ycxx.unit;

namespace ast = ycxx::ast;
namespace lex = ycxx::lex;
namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
namespace trace = ycxx::trace;
using ycxx::unit::check;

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
    if (detail.contains("C prototype inspect ["))
      check(json.contains(detail), "interactive and JSON events contain the same placed array bound");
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

std::optional<ast::QualType> signature(pl::Session& session, pl::TuId tu) {
  const auto& unit = session.get<pl::TuUnit>(tu);
  for (const auto& entity : unit.entities)
    if (entity.name == "inspect") return session.interners().canonical(entity.type);
  return std::nullopt;
}

std::optional<std::vector<std::uint8_t>> image(pl::Session& session) {
  const auto& native = session.get<pl::Tu>({c});
  if (!native.object || !native.errors.empty()) return std::nullopt;
  auto linked = pl::link_executable(std::span(&*native.object, 1), "array-prototype");
  if (!linked) return std::nullopt;
  return std::move(*linked);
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

}  // namespace

int main() {
  prototype_lists();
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
  return ycxx::unit::result("pipeline.c23_array_prototype");
}
