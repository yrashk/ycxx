import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.obj;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.unit;

namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
using ycxx::unit::check;

namespace {

constexpr pl::TuId program{0}, assertion_only{1};
constexpr auto header_path = "/c23-assert/limits.h";
constexpr auto initial = "#define CODE 41\nstatic_assert(CODE > 0, \"require a positive code\");\n";
constexpr auto invalid = "#define CODE 0\nstatic_assert(CODE > 0, \"require a positive code\");\n";
constexpr auto invalid_arithmetic = "#define TRAP (7 / 0)\nstatic_assert(1 && TRAP);\n#define CODE 41\n";
constexpr auto restored = "\n#define CODE 41\nstatic_assert(CODE > 0, \"require a positive code\");\n";

void sources(pl::Session& session) {
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &ycxx::ast::x86_64_linux;
  session.set_source(program, "/c23-assert/main.c", "#include \"limits.h\"\nint main(void) { return CODE; }\n",
                     "main.o", {}, config);
  session.set_source(assertion_only, "/c23-assert/empty.c", "#include \"limits.h\"\n", "empty.o", {}, config);
}

void header(pl::Session& session, std::string text) {
  session.db().set<pp::FileContent>(pp::path_id(header_path), std::move(text));
}

std::optional<std::vector<std::uint8_t>> image(pl::Session& session) {
  const auto& result = session.get<pl::Tu>({program});
  if (!result.object || !result.errors.empty()) return std::nullopt;
  auto linked = pl::link_executable(std::span(&*result.object, 1), "c23-assertion");
  if (!linked) return std::nullopt;
  return std::move(*linked);
}

// N3096 §6.5.7 vs C++ [expr.shift]. Reuse the very same input path
// and tokens in one session, changing only the effective language.
void shift_language_controls() {
  using enum ycxx::lex::SourceStandard;
  pl::Session session;
  const auto analyze = [&](ycxx::lex::SourceStandard language, std::string source) -> const pl::FrontResult& {
    pp::Config config;
    config.standard = language;
    config.target = &ycxx::ast::x86_64_linux;
    config.compatibility = ycxx::ast::Compatibility::spec;
    session.set_source(program, "/c23-assert/shift.h", std::move(source), "shift.o", {}, config);
    return session.get<pl::TuFront>(program);
  };
  for (const auto text : {"static_assert((-3 << 1) == -6);", "static_assert((2 << 30) < 0);"}) {
    check(!analyze(cxx26, text).has_errors(), "C++26 signed left shift has modular semantics");
    const auto& c = analyze(c23, text);
    check(c.has_errors() && c.messages.size() == 1 && c.messages.front().where.ends_with("shift.h:1:16") &&
          c.messages.front().text.contains("not an integer constant expression"), text);
    check(!analyze(cxx26, text).has_errors(), "switching back clears the C-only shift failure");
  }
  for (const auto language : {c23, cxx26}) {
    check(analyze(language, "static_assert(1U << 4294967296ULL);").has_errors(),
          "neither language truncates the wide shift count to zero");
    check(!analyze(language, "static_assert(1U << 31ULL);").has_errors(),
          "both languages recover on an in-range wide count");
  }
}

// N3096 §§6.5.1.1, 6.6. Both the assertion evaluator and native
// lowering see the selected child. Only the type of the controller matters.
void generic_header_edits() {
  pl::Session warm;
  sources(warm);
  constexpr auto valid = "static_assert(_Generic(1 / 0, int: 41, default: 9 / 0) == 41);\n"
                         "#define CODE _Generic(1u, unsigned: 41, default: 9 / 0)\n";
  header(warm, valid);
  const auto selected = image(warm);
  check(selected.has_value(), "the controller and skipped arm perform no division");
  header(warm, "static_assert(41 == 41);\n#define CODE 41\n");
  check(selected && image(warm) == selected, "native output agrees with the selected result alone");

  const auto reject = [&](std::string text, std::string_view token, std::string_view diagnostic) {
    const auto column = text.find(token) + 1;
    header(warm, std::move(text));
    const auto& front = warm.get<pl::TuFront>(program);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().where.ends_with(std::format("limits.h:1:{}", column)) &&
          front.messages.front().text.contains(diagnostic) && !image(warm),
          "a failed generic selection points into the edited association and blocks native output");
  };
  reject("static_assert(_Generic(1u / 0, int: 41, default: 9 / 0) == 41);\n#define CODE 41\n",
         "9 / 0", "division by zero");
  reject("static_assert(_Generic(1, int: 41, default: missing) == 41);\n#define CODE 41\n",
         "missing", "integer constant expression");
  header(warm, valid);
  pl::Session cold;
  sources(cold);
  header(cold, valid);
  const auto repaired = image(warm);
  check(selected && repaired == selected && repaired == image(cold),
        "header restoration replaces both evaluation and skipped-arm diagnostics");
}

void escaped_assertion_trace() {
  pl::Session session;
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &ycxx::ast::x86_64_linux;
  session.set_source(program, "/c23-assert/\033[31m.c", "#define SAFE 1\nstatic_assert(SAFE);\n",
                     "escaped.o", {}, config);
  const auto& front = session.get<pl::TuFront>(program);
  const auto& trace = pl::TuFront::show(front);
  check(!front.has_errors() && !trace.contains('\033') &&
        trace.contains("C StaticAssert at /c23-assert/\\u{1b}[31m.c:2:1") &&
        trace.contains("condition at /c23-assert/\\u{1b}[31m.c:2:15 (spelled at /c23-assert/\\u{1b}[31m.c:1:14)"),
        "escape the control byte in the assertion, expansion and macro spelling paths");
}

// Change only compatibility, retaining the source, path, target and language.
void shift_compatibility_controls() {
  using enum ycxx::ast::Compatibility;
  const auto probe = [](pl::Session& session, ycxx::ast::Compatibility mode) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &ycxx::ast::x86_64_linux;
    config.compatibility = mode;
    session.set_source(program, "/c23-assert/sign.c",
        "static_assert(2 << 30);\nstatic_assert((3 << 30) == -1073741824);\n"
        "static_assert(1LL << 63);\nint main(void) { return 0; }\n", "sign.o", {}, config);
    const auto& front = session.get<pl::TuFront>(program);
    const auto& trace = pl::TuFront::show(front);
    auto native = image(session);
    if (mode == clang) {
      check(!front.has_errors() && native && trace.contains("C StaticAssert at /c23-assert/sign.c:3:1"),
            "Clang mode accepts all three sign-bit assertions");
    } else {
      check(front.has_errors() && front.messages.size() == 1 && !native && trace.empty() &&
            front.messages.front().where.ends_with("sign.c:1:15") &&
            front.messages.front().text.ends_with(": signed integer overflow"),
            "spec and GCC modes reject the first shift without stale trace or output");
    }
    return std::pair{trace, std::move(native)};
  };
  pl::Session warm;
  const auto initial_result = probe(warm, clang);
  for (const auto mode : {spec, clang, gcc, clang}) {
    pl::Session cold;
    const auto result = probe(warm, mode);
    check(result == probe(cold, mode), "a compatibility-only edit matches a cold compilation");
    if (mode == clang) check(result == initial_result, "restoring Clang mode restores the trace and executable");
  }
}

}  // namespace

int main() {
  shift_language_controls();
  generic_header_edits();
  shift_compatibility_controls();
  escaped_assertion_trace();
  pl::Session warm;
  sources(warm);
  header(warm, initial);
  const auto first = image(warm);
  const auto first_trace = pl::TuFront::show(warm.get<pl::TuFront>(program));
  check(first && first_trace.contains("C StaticAssert at /c23-assert/limits.h:2:1") &&
        first_trace.contains("condition at /c23-assert/limits.h:2:15"),
        "trace the accepted assertion and its condition to the physical header and macro invocation");
  const auto& empty = warm.get<pl::Tu>({assertion_only});
  check(empty.object && empty.errors.empty() && empty.object->symbols.empty() &&
        std::ranges::all_of(empty.object->sections, [](const auto& section) { return section.size() == 0; }),
        "an assertion-only C translation unit emits no symbols or section bytes");

  header(warm, invalid);
  const auto& failed = warm.get<pl::TuFront>(program);
  check(failed.has_errors() && failed.messages.size() == 1 &&
        failed.messages.front().where.ends_with("limits.h:2:15") &&
        failed.messages.front().text == "static assertion failed: require a positive code" &&
        pl::TuFront::show(failed).empty() && !image(warm),
        "a false header assertion replaces the earlier trace with a located diagnostic and blocks native output");

  header(warm, invalid_arithmetic);
  const auto& arithmetic = warm.get<pl::TuFront>(program);
  check(arithmetic.has_errors() && arithmetic.messages.size() == 1 &&
        arithmetic.messages.front().where.ends_with("limits.h:2:20") &&
        arithmetic.messages.front().text.contains("not an integer constant expression") && !image(warm),
        "an evaluated arithmetic error points to the nested macro invocation in the header");

  header(warm, restored);
  pl::Session cold;
  sources(cold);
  header(cold, restored);
  const auto repaired = image(warm);
  const auto repaired_trace = pl::TuFront::show(warm.get<pl::TuFront>(program));
  check(first && repaired == first && repaired == image(cold) &&
        repaired_trace == pl::TuFront::show(cold.get<pl::TuFront>(program)) &&
        repaired_trace.contains("limits.h:3:1"),
        "repair restores cold native output and updates the assertion's location");
  return ycxx::unit::result("pipeline.c23_static_assertion");
}
