// Phase 4 (ycxx.pp): include resolution, object-like replacement, the questions a region records,
// reuse of regions whose traces verify, and incremental equals cold over edit sequences
// (DECISIONS §4.2). `-E` output is compared with Clang's by the preprocess tests (tests/own/pp).
import std;
import ycxx.ast.target;
import ycxx.engine;
import ycxx.pp;
import ycxx.unit;

using namespace ycxx;
using pp::Tk;
using unit::check;

namespace {

// Files in memory.
class MemHost final : public pp::Host {
public:
  std::map<std::string, std::string> files;
  std::optional<std::string> read(const std::string& path) override {
    auto it = files.find(path);
    if (it == files.end()) return std::nullopt;
    return it->second;
  }
};

// A region's tokens spelled, space-separated.
std::string text(const pp::Region& r) {
  std::string out;
  for (std::size_t i = 0; i + 1 < r.tokens.size(); ++i) {
    if (!out.empty()) out += ' ';
    out += r.spelling(r.tokens[i]);
  }
  return out;
}

std::vector<lex::LexDiag> kinds(const pp::Preprocessed& p) {
  std::vector<lex::LexDiag> out;
  for (const pp::Diag& d : p.diags) out.push_back(d.kind);
  return out;
}

pp::Preprocessed run(pp::Session& s, MemHost& h, std::string_view main = "main.cpp") {
  return pp::preprocess(s, h.files.at(std::string(main)), main);
}

void includes() {
  MemHost h;
  h.files["dir/main.cpp"] = "#include \"a.h\"\n#include <b.h>\n#include <c.h>\nint m;\n";
  h.files["dir/a.h"] = "int a;\n#include \"sub/d.h\"\n";
  h.files["dir/sub/d.h"] = "int d;\n#include \"e.h\"\n";
  h.files["dir/sub/e.h"] = "int e;\n";
  h.files["inc1/b.h"] = "int b1;\n";
  h.files["inc1/c.h"] = "int c1;\n#include_next <c.h>\n";
  h.files["inc2/c.h"] = "int c2;\n";
  pp::Config cfg;
  cfg.angle_dirs = {"inc1", "inc2"};
  pp::Session s(h, cfg);
  auto p = run(s, h, "dir/main.cpp");
  check(p.diags.empty(), "includes resolve");
  check(text(p.region) == "int a ; int d ; int e ; int b1 ; int c1 ; int c2 ; int m ;", "included text in order");
  check(p.region.file_names ==
            std::vector<std::string>{"dir/main.cpp", "dir/a.h", "dir/sub/d.h", "dir/sub/e.h", "inc1/b.h", "inc1/c.h", "inc2/c.h"},
        "presumed names");
  check(p.region.locs[3].file == 2 && p.region.locs[3].offset == 0, "a header's token is located in its file");

  h.files["dir/main.cpp"] = "int x;\n#include \"missing.h\"\nint y;\n";
  auto miss = run(s, h, "dir/main.cpp");
  check(kinds(miss) == std::vector{lex::LexDiag::include_not_found}, "a missing header");
  check(miss.diags[0].offset == 16 && text(miss.region) == "int x ;", "is located at its name and stops phase 4");
  check(pp::message(s, s.files.id("dir/main.cpp"), "dir/main.cpp", miss.diags[0]).text ==
            "no readable header was found in the include search path: \"missing.h\"",
        "a missing include reports its written name");

  // [cpp.include]/4: the macro-replaced forms.
  h.files["dir/main.cpp"] = "#define Q \"a.h\"\n#define A <b.h>\n#include Q\n#include A\n";
  check(text(run(s, h, "dir/main.cpp").region) == "int a ; int d ; int e ; int b1 ;", "#include pp-tokens");
  h.files["dir/main.cpp"] = "#include\n#include x\n#include <b.h> junk\n";
  check(kinds(run(s, h, "dir/main.cpp")) ==
            std::vector{lex::LexDiag::include_expected, lex::LexDiag::include_expected, lex::LexDiag::extra_tokens},
        "malformed includes");

  // `#pragma once`: the second include is skipped.
  h.files["dir/o.h"] = "#pragma once\nint o;\n";
  h.files["dir/main.cpp"] = "#include \"o.h\"\n#include \"o.h\"\n#pragma once\n";
  auto once = run(s, h, "dir/main.cpp");
  check(text(once.region) == "int o ;" && kinds(once) == std::vector{lex::LexDiag::pragma_once_in_main}, "#pragma once");
}

void module_import_operands() {
  MemHost host;
  host.files["unit.h"] = "#define FROM_HEADER 9\nint not_textually_included;\n";
  pp::Config cfg;
  cfg.angle_dirs = {"."};
  pp::Session session(host, cfg);
  const auto result = pp::preprocess(session,
      "#define QUOTED \"unit.h\"\n#define ANGLED <unit.h>\n#define NAME choice.core\n"
      "import \"unit.h\";\nimport QUOTED;\nexport import ANGLED;\nimport NAME;\nint value = FROM_HEADER;\n",
      "importer.cpp");
  check(kinds(result) == std::vector(3, lex::LexDiag::header_unit_unsupported),
        "the frontend rejects header declarations after preprocessing their macros");
  check(text(result.region) ==
            "import \"unit.h\" ; import \"unit.h\" ; export import <unit.h> ; import choice . core ; int value = 9 ;" &&
            result.region.tokens.front().has(lex::tok_flag::directive),
        "all header spellings retain their directive and import macros without splicing declarations");
}

void reconstructed_header_whitespace() {
  MemHost host;
  host.files["unit.h"] = "#define HEADER_VALUE 1\n";
  host.files[" unit.h"] = "#define HEADER_VALUE 2\n";
  host.files["unit.h "] = "#define HEADER_VALUE 3\n";
  host.files[" unit.h "] = "#define HEADER_VALUE 4\n";
  host.files["two spaces.h"] = "#define HEADER_VALUE 5\n";
  host.files[" leading.h"] = "";
  host.files["trailing.h "] = "";
  host.files[" both.h "] = "";
  host.files[" "] = "#define HEADER_VALUE 6\n";
  host.files["inc1/next.h"] = "#if __has_include_next(< next.h >)\n#define FOUND_NEXT 1\n#endif\n";
  host.files["inc2/ next.h "] = "";
  struct Case {
    std::string_view operand;
    std::array<int, 3> values;
  };
  constexpr Case operands[]{
      {"<unit.h>", {1, 1, 1}}, {"< unit.h>", {1, 2, 2}},
      {"<unit.h >", {1, 1, 3}}, {"< unit.h >", {1, 2, 4}},
      {"<two    spaces.h>", {5, 5, 5}}, {"<unit.h>", {1, 1, 1}},
  };
  constexpr Case probes[]{
      {"< leading.h>", {0, 1, 1}}, {"<trailing.h >", {0, 0, 1}}, {"< both.h >", {0, 0, 1}},
  };
  constexpr std::array modes{ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang};
  for (std::size_t i = 0; i < modes.size(); ++i) {
    pp::Config cfg;
    cfg.compatibility = modes[i];
    cfg.angle_dirs = {".", "inc1", "inc2"};
    pp::Session warm(host, cfg);
    for (const auto& example : operands) {
      const auto expected = std::format("int value = {} ;", example.values[i]);
      for (const std::string_view directive : {"#include HEADER", "import HEADER;"}) {
        const auto source = std::format("#define HEADER {}\n{}\nint value = HEADER_VALUE;\n", example.operand, directive);
        pp::Session cold(host, cfg);
        const auto resident = pp::preprocess(warm, source, "whitespace.cpp");
        const auto fresh = pp::preprocess(cold, source, "whitespace.cpp");
        check(text(resident.region) == text(fresh.region) && kinds(resident) == kinds(fresh),
              "header operand edits agree in cold and resident phase four");
        check(text(resident.region).ends_with(expected), "header reconstruction selects the expected file");
      }
    }
    for (const auto& example : probes) {
      const auto source = std::format("#define HEADER {}\n#if __has_include(HEADER)\nint value = 1;\n"
                                      "#else\nint value = 0;\n#endif\n", example.operand);
      const auto result = pp::preprocess(warm, source, "whitespace.cpp");
      check(result.diags.empty() && text(result.region) == std::format("int value = {} ;", example.values[i]),
            "has_include uses the same reconstructed header name");
    }
    for (const std::string_view directive : {"#include < unit.h >", "import < unit.h >;"}) {
      const auto source = std::format("{}\nint value = HEADER_VALUE;\n", directive);
      const auto result = pp::preprocess(warm, source, "whitespace.cpp");
      check(text(result.region).ends_with("int value = 4 ;"), "a written header-name token retains both spaces");
    }
    const auto includes_next = pp::preprocess(warm, "#include <next.h>\nint value = FOUND_NEXT;\n", "whitespace.cpp");
    check(includes_next.diags.empty() && text(includes_next.region) == "int value = 1 ;",
          "a written header-name token keeps both spaces in has_include_next");

    const auto whitespace_include = pp::preprocess(warm,
        "#define HEADER < >\n#include HEADER\nint value = HEADER_VALUE;\n", "whitespace.cpp");
    const auto whitespace_import = pp::preprocess(warm,
        "#define HEADER < >\nimport HEADER;\nint value = HEADER_VALUE;\n", "whitespace.cpp");
    const auto whitespace_probe = pp::preprocess(warm,
        "#define HEADER < >\n#if __has_include(HEADER)\nint found;\n#endif\n", "whitespace.cpp");
    if (modes[i] == ast::Compatibility::clang) {
      check(whitespace_include.diags.empty() && text(whitespace_include.region) == "int value = 6 ;" &&
                text(whitespace_import.region).ends_with("int value = 6 ;"),
            "Clang selects a one-space header name for include and import");
    } else {
      check(kinds(whitespace_include) == std::vector{lex::LexDiag::include_expected} &&
                text(whitespace_import.region).ends_with("int value = HEADER_VALUE ;"),
            "spec and GCC leave the one-space header's macros inactive after include or import");
    }
    if (modes[i] == ast::Compatibility::gcc) {
      check(kinds(whitespace_import) == std::vector{lex::LexDiag::header_unit_unsupported} &&
                text(whitespace_import.region).starts_with("import \"\" ;"),
            "GCC preprocesses an empty angle header import to an empty quoted operand");
    }
    if (modes[i] == ast::Compatibility::spec) {
      check(kinds(whitespace_probe) == std::vector{lex::LexDiag::include_expected} && text(whitespace_probe.region).empty(),
            "spec rejects a reconstructed angle operand with no non-whitespace spelling");
    } else {
      check(whitespace_probe.diags.empty() && text(whitespace_probe.region) == "int found ;",
            "GCC and Clang find a one-space header name in has_include");
    }
  }
}

void module_import_angle_arguments() {
  MemHost host;
  host.files["unit.h"] = "#define FROM_HEADER 67\n";
  host.files[" unit.h"] = "#define FROM_HEADER 70\n";
  host.files[" unit.h "] = "#define FROM_HEADER 71\n";
  struct Case {
    std::string_view definition;
    std::string_view operand;
    bool gcc_imports;
  };
  constexpr Case direct_cases[]{
      {"#define HEADER(name) <name.h>\n", "HEADER(unit)", false},
      {"#define HEADER(name) <name>\n#define NAME unit.h\n", "HEADER(NAME)", false},
      {"#define HEADER() <unit.h>\n", "HEADER()", true},
      {"#define HEADER(name) name\n", "HEADER(<unit.h>)", true},
      {"#define HEADER(name) name\n", "HEADER(\"unit.h\")", true},
      {"#define HEADER(name) <name ## it.h>\n", "HEADER(un)", true},
      {"#define HEADER(name) <u ## name.h>\n", "HEADER(nit)", true},
      {"#define HEADER(name, suffix) <name ## suffix.h>\n", "HEADER(unit,)", true},
      {"#define HEADER(name, ext) <name ## it.ext>\n", "HEADER(un,h)", false},
      {"#define MAKE(suffix) un ## suffix\n#define HEADER(name) <name.h>\n", "HEADER(MAKE(it))", false},
      {"#define HEADER(name) <name.h>\n", "HEADER(unit)", false},
  };
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config cfg;
    cfg.compatibility = mode;
    cfg.angle_dirs = {"."};
    pp::Session warm(host, cfg);
    for (const auto& example : direct_cases) {
      const auto source = std::format("{}export import {};\nint observed = FROM_HEADER;\n",
                                      example.definition, example.operand);
      pp::Session cold(host, cfg);
      const auto resident = pp::preprocess(warm, source, "importer.cpp");
      const auto fresh = pp::preprocess(cold, source, "importer.cpp");
      const bool imported = mode != ast::Compatibility::gcc || example.gcc_imports;
      check(text(resident.region) == text(fresh.region) && kinds(resident) == kinds(fresh),
            "angle operand edits and restoration agree cold and resident");
      check(resident.region.tokens[0].has(lex::tok_flag::directive) &&
                resident.region.tokens[1].has(lex::tok_flag::directive) &&
                resident.region.tokens[2].kind == (imported ? Tk::header_name : Tk::less),
            "export and import retain their markings and the operand follows its compatibility mode");
      check(text(resident.region).ends_with(imported ? "int observed = 67 ;" : "int observed = FROM_HEADER ;"),
            "only the reconstructed header token supplies header macro definitions");
    }
    const auto included = pp::preprocess(warm,
        "#define HEADER(name) <name.h>\n#include HEADER(unit)\nint observed = FROM_HEADER;\n", "importer.cpp");
    check(kinds(included).empty() && text(included.region) == "int observed = 67 ;",
          "a textual include accepts the directly substituted angle operand in every mode");

    constexpr std::string_view spaced =
        "#define HEADER(name) < name.h >\nimport HEADER(unit);\nint observed = FROM_HEADER;\n";
    pp::Session cold(host, cfg);
    const auto resident = pp::preprocess(warm, spaced, "importer.cpp");
    const auto fresh = pp::preprocess(cold, spaced, "importer.cpp");
    const std::string_view expected = mode == ast::Compatibility::gcc ? "int observed = FROM_HEADER ;" :
                                      mode == ast::Compatibility::clang ? "int observed = 71 ;" : "int observed = 67 ;";
    check(text(resident.region) == text(fresh.region) && kinds(resident) == kinds(fresh) &&
              text(resident.region).ends_with(expected),
          "argument substitution and boundary whitespace agree in cold and resident header imports");
  }
}

void header_unit_macros() {
  MemHost host;
  host.files["a.h"] =
      "#ifdef IMPORTER\n#error importer macro leaked into header\n#endif\n"
      "#if __COUNTER__ != 0\n#error importer counter leaked into header\n#endif\n"
      "#define OBSERVED 10\n#define UNCONFIGURED 27\n#undef UNCONFIGURED\n"
      "#if CONFIGURED == 7\n#define FROM_CONFIG 7\n#else\n#define FROM_CONFIG 8\n#endif\n";
  host.files["b.h"] = "#define OBSERVED 20\n";
  host.files["erase.h"] = "import \"a.h\";\n#undef OBSERVED\n";
  constexpr std::string_view input =
      "#define IMPORTER 1\n#undef CONFIGURED\nint first_counter = __COUNTER__;\n"
      "import \"a.h\";\nimport \"b.h\";\nimport \"erase.h\";\n"
      "import \"a.h\";\nint observed = OBSERVED;\n"
      "int second_counter = __COUNTER__;\n#ifdef CONFIGURED\n#error imported a command-line macro\n#endif\n"
      "int configured = FROM_CONFIG;\n#ifdef UNCONFIGURED\n#error imported an undefined macro\n#endif\n"
      "#undef OBSERVED\nimport \"b.h\";\n#ifdef OBSERVED\n#error reactivated an undefined macro\n#endif\n";
  pp::Config cfg;
  cfg.macros = {{"CONFIGURED", "7"}};
  pp::Session warm(host, cfg);
  auto [first, diagnostics] = pp::preprocess_to_text(warm, input, "main.cpp");
  check(diagnostics.empty() && first.contains("int observed = 20;") && first.contains("int configured = 7;") &&
            first.contains("int first_counter = 0;") && first.contains("int second_counter = 1;"),
        "header preprocessing is independent and undefinitions follow individual imports");
  const auto region = pp::preprocess(warm, input, "main.cpp").region;
  check(std::ranges::contains(region.dependencies, std::string("a.h")) &&
            std::ranges::contains(region.dependencies, std::string("b.h")) &&
            std::ranges::contains(region.dependencies, std::string("erase.h")),
        "the importer observes header contents as dependencies");

  host.files["b.h"] = "#define OBSERVED 31\n";
  warm.files.new_generation();
  auto [edited, edited_diagnostics] = pp::preprocess_to_text(warm, input, "main.cpp");
  pp::Session cold(host, cfg);
  auto [fresh, fresh_diagnostics] = pp::preprocess_to_text(cold, input, "main.cpp");
  check(edited_diagnostics.empty() && fresh_diagnostics.empty() && edited == fresh &&
            edited.contains("int observed = 31;"),
        "a header edit produces identical resident and cold macro values");

  cfg.macros = {{"CONFIGURED", "8"}};
  pp::Session alternate(host, cfg);
  auto [configured, configured_diagnostics] = pp::preprocess_to_text(alternate, input, "main.cpp");
  check(configured_diagnostics.empty() && configured.contains("int configured = 8;"),
        "header macros use the selected preprocessing configuration");

  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    cfg.compatibility = mode;
    pp::Session session(host, cfg);
    constexpr std::string_view imports = "import \"a.h\";\nimport \"b.h\";\n";
    auto [unused, unused_diagnostics] = pp::preprocess_to_text(session,
        std::string(imports) + "#if !defined(OBSERVED)\n#error missing imported macro\n#endif\n", "main.cpp");
    check(unused_diagnostics.empty(), "conflicting definitions can remain present and unused");
    auto [used, used_diagnostics] = pp::preprocess_to_text(session,
        std::string(imports) + "int observed = OBSERVED;\n", "main.cpp");
    const bool clang = mode == ast::Compatibility::clang;
    check(used_diagnostics.size() == 1 && used_diagnostics.front().message.line == 3 &&
              used_diagnostics.front().kind ==
                  (clang ? lex::LexDiag::imported_macro_ambiguous : lex::LexDiag::imported_macro_conflict),
          "a macro conflict is diagnosed at replacement");
    check(used.contains(clang ? "int observed = 31;" : "int observed = OBSERVED;"),
          "Clang mode warns and expands the most recently introduced definition");

    auto [fragment, fragment_diagnostics] = pp::preprocess_to_text(session,
        "module;\nimport \"b.h\";\nexport module sample;\nint observed = OBSERVED;\n", "fragment.cppm");
    if (mode == ast::Compatibility::spec) {
      check(fragment_diagnostics.size() == 1 && fragment_diagnostics.front().message.line == 2 &&
                fragment_diagnostics.front().kind == lex::LexDiag::global_module_text,
            "spec diagnoses a header import written in the global module fragment");
    } else {
      check(fragment_diagnostics.empty() && fragment.contains("int observed = 31;"),
            "peer modes import the macros from a header written in the global module fragment");
    }
  }

  host.files["cycle.h"] = "import \"cycle.h\";\n";
  pp::Session cyclic(host);
  auto [cycle, cycle_diagnostics] = pp::preprocess_to_text(cyclic, "import \"cycle.h\";\n", "main.cpp");
  check(cycle_diagnostics.size() == 1 && cycle_diagnostics.front().kind == lex::LexDiag::header_unit_cycle &&
            cycle_diagnostics.front().message.file == "cycle.h",
        "recursive header imports diagnose the cycle in the independently preprocessed header");
}

void header_unit_embed_queries() {
  constexpr auto main = "/job/src/importer.cpp";
  constexpr auto early = "/job/early/payload.bin";
  constexpr auto late = "/job/late/payload.bin";
  constexpr std::string_view input = "import \"relay.h\";\nint observed = RESOURCE_QUERY;\n";
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    host.files["/job/src/relay.h"] = "import \"probe.h\";\n";
    host.files["/job/src/probe.h"] = R"cpp(#if __has_embed(<payload.bin>) == __STDC_EMBED_FOUND__
#define RESOURCE_QUERY 29
#elif __has_embed(<payload.bin>) == __STDC_EMBED_EMPTY__
#define RESOURCE_QUERY 43
#else
#define RESOURCE_QUERY 11
#endif
)cpp";
    pp::Config config;
    config.compatibility = mode;
    config.embed_dirs = {"/job/early", "/job/late"};
    pp::Session warm(host, config);
    const auto check_state = [&](int value) {
      warm.files.new_generation();
      pp::Session cold(host, config);
      const auto [live, live_reports] = pp::preprocess_to_text(warm, input, main);
      const auto [fresh, fresh_reports] = pp::preprocess_to_text(cold, input, main);
      check(live_reports.empty() && fresh_reports.empty() && live == fresh &&
                live.contains(std::format("int observed = {};", value)),
            "an unchanged importer observes the ordered embed resource search of its nested header unit");
    };
    check_state(11);
    host.files[late] = "q";
    check_state(29);
    host.files[early] = "";
    check_state(43);
    host.files.erase(early);
    check_state(29);
    host.files.erase(late);
    check_state(11);
  }
}

void header_unit_parameter_spellings() {
  constexpr std::string_view left =
      "#define ADD(x, ...) x __VA_OPT__(+ __VA_ARGS__)\n"
      "#define EMPTY_ADD(x, ...) x __VA_OPT__(+ __VA_ARGS__)\n"
      "#define JOIN(x, ...) x ## __VA_ARGS__\n"
      "#define SPELL(x, ...) #x __VA_OPT__(#__VA_ARGS__)\n"
      "#define SWAP(x, y) (x - y)\n#define ROLE(x, y) x\n";
  constexpr std::string_view edited =
      "#define ADD(x, ...) x __VA_OPT__(- __VA_ARGS__)\n"
      "#define EMPTY_ADD(x, ...) x __VA_OPT__(- __VA_ARGS__)\n"
      "#define JOIN(x, ...) x ## __VA_ARGS__\n"
      "#define SPELL(x, ...) #x __VA_OPT__(#__VA_ARGS__)\n"
      "#define SWAP(a, b) (a - b)\n#define ROLE(a, b) a\n";
  constexpr std::string_view input =
      "import \"left.h\";\nimport \"right.h\";\n"
      "int observed = ADD(40, 2);\nint empty = EMPTY_ADD(42);\nint pasted = JOIN(4, 2);\n"
      "const char* stringized = SPELL(40, 2);\nint swapped = SWAP(43, 1);\nint role = ROLE(42, 0);\n";
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    host.files["right.h"] =
        "#define ADD(y, ...) y __VA_OPT__(+ __VA_ARGS__)\n"
        "#define EMPTY_ADD(y, ...) y __VA_OPT__(+ __VA_ARGS__)\n"
        "#define JOIN(y, ...) y ## __VA_ARGS__\n"
        "#define SPELL(y, ...) #y __VA_OPT__(#__VA_ARGS__)\n"
        "#define SWAP(y, x) (x - y)\n#define ROLE(y, z) x\n";
    pp::Config cfg;
    cfg.compatibility = mode;
    pp::Session warm(host, cfg);
    const bool clang = mode == ast::Compatibility::clang;
    const auto expected = clang ? lex::LexDiag::imported_macro_ambiguous : lex::LexDiag::imported_macro_conflict;
    for (const std::string_view definition : {left, edited, left}) {
      host.files["left.h"] = std::string(definition);
      warm.files.new_generation();
      pp::Session cold(host, cfg);
      const auto [resident, warm_diagnostics] = pp::preprocess_to_text(warm, input, "main.cpp");
      const auto [fresh, cold_diagnostics] = pp::preprocess_to_text(cold, input, "main.cpp");
      const std::size_t count = clang ? (definition == edited ? 4 : 0) : 6;
      const auto matches = [&](const auto& diagnostics) {
        return diagnostics.size() == count && std::ranges::all_of(diagnostics, [&](const auto& diag) {
          return diag.kind == expected;
        });
      };
      check(resident == fresh && matches(warm_diagnostics) && matches(cold_diagnostics),
            "the earlier header's edit changes expansion diagnostics equally cold and resident");
      if (clang)
        check(resident.contains("int observed = 40 + 2;") && resident.contains("int empty = 42") &&
                  resident.contains("int pasted = 42;") &&
                  resident.contains("\"40\" \"2\"") && resident.contains("int swapped = (1 - 43);") &&
                  resident.contains("int role = x;"),
              "Clang mode accepts equal spellings and corresponding parameter positions at expansion");
    }

    constexpr std::string_view local = "#define ADD(y, ...) y __VA_OPT__(+ __VA_ARGS__)\n";
    constexpr std::string_view header_import = "import \"left.h\";\n";
    constexpr std::string_view use = "int observed = ADD(40, 2);\n";
    const auto before = pp::preprocess_to_text(warm, std::string(local) + std::string(header_import) + std::string(use),
                                               "before.cpp");
    check(before.second.size() == (clang ? 0 : 1), "a preceding local definition is compared at expansion");
    const auto after = pp::preprocess_to_text(warm, std::string(header_import) + std::string(local), "after.cpp");
    check(after.second.size() == 1 && after.second.front().message.line == 2 &&
              after.second.front().kind == (clang ? lex::LexDiag::imported_macro_redefined : expected),
          "a written redefinition still compares parameter spellings");
    const auto textual = pp::preprocess_to_text(warm, "#define ADD(x, ...) x __VA_OPT__(+ __VA_ARGS__)\n" + std::string(local),
                                                "textual.cpp");
    check(textual.second.size() == 1 && textual.second.front().kind == lex::LexDiag::macro_redefined,
          "textual macro redefinitions remain spelling-sensitive");

    host.files["first.h"] = "#define PICK(x, y) x\n";
    host.files["second.h"] = "#define PICK(y, x) x\n";
    host.files["third.h"] = "#define PICK(y, z) z\n";
    warm.files.new_generation();
    const std::array<std::string_view, 3> contenders{
        "import \"first.h\";\n", "import \"second.h\";\n", "import \"third.h\";\n"};
    std::array<std::size_t, 3> order{0, 1, 2};
    do {
      std::string source;
      for (const std::size_t index : order) source += contenders[index];
      source += "int observed = PICK(42, 99);\n";
      const auto [output, diagnostics] = pp::preprocess_to_text(warm, source, "three.cpp");
      check(diagnostics.size() == 1 && diagnostics.front().kind == expected && diagnostics.front().message.line == 4,
            "a pair of disagreeing definitions diagnoses in every import order");
      if (clang)
        check(output.contains(order.back() == 0 ? "int observed = 42;" : "int observed = 99;"),
              "Clang mode keeps the selected expansion when other definitions disagree");
    } while (std::ranges::next_permutation(order).found);
    const auto preceding = pp::preprocess_to_text(warm,
        "#define PICK(x, y) x\nimport \"third.h\";\nimport \"second.h\";\nint observed = PICK(42, 99);\n",
        "local-three.cpp");
    check(preceding.second.size() == 1 && preceding.second.front().kind == expected,
          "a preceding local definition also participates in every expansion comparison");
  }
}

void included_module_imports() {
  MemHost host;
  host.files["values.h"] = "#define VALUE 42\n";
  host.files["outer.h"] = "#include \"inner.h\"\n";
  host.files["inner.h"] = "import \"values.h\";\nimport dependency;\n";
  host.files["once.h"] = "#pragma once\nimport \"values.h\";\n";
  host.files["named-outer.h"] = "#include \"named-inner.h\"\n";
  host.files["named-inner.h"] = "import dependency;\n";
  for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config cfg;
    cfg.compatibility = mode;
    pp::Session session(host, cfg);
    const std::string include = "#include \"outer.h\"\n";
    const std::string declaration = "export module example;\n";
    const std::string use = "int observed = VALUE;\n";
    const std::array permitted{include + use, "module;\n" + include + declaration + use,
                               declaration + "module :private;\n" + include + use};
    const std::string purview = declaration + include + use;
    for (const auto& control : permitted) {
      auto [text, diagnostics] = pp::preprocess_to_text(session, control, "main.cppm");
      check(diagnostics.empty() && text.contains("int observed = 42;"), "inclusion outside the module group");

      auto result = pp::preprocess(session, purview, "main.cppm");
      const int expected = mode == ast::Compatibility::clang ? 0 : 2;
      check(std::ranges::count(kinds(result), lex::LexDiag::module_import_inclusion) == expected,
            "both nested imports in the named module group must use the selected diagnostic");
      auto [shown, errors] = pp::preprocess_to_text(session, purview, "main.cppm");
      check(errors.size() == (mode == ast::Compatibility::spec ? 2u : 0u) &&
                shown.contains("int observed = 42;"),
            "preprocess output retains imports and only spec diagnoses them");
    }
    auto [guarded, diagnostics] = pp::preprocess_to_text(session,
        "module;\n#include \"once.h\"\nexport module example;\n#include \"once.h\"\n" + use, "main.cppm");
    check(diagnostics.empty() && guarded.contains("int observed = 42;"),
          "an already included pragma-once header produces no new import");

    // Named-only imports leave the nested regions cacheable.
    const std::string named = "#include \"named-outer.h\"\n";
    const auto kind = lex::LexDiag::module_import_inclusion;
    check(std::ranges::count(kinds(pp::preprocess(session, named, "cache.cppm")), kind) == 0,
          "ordinary inclusion initially caches both nested named-import regions");
    const auto before_reuse = session.stats.computed;
    auto outside = pp::preprocess(session, named + "int different;\n", "cache.cppm");
    check(std::ranges::count(kinds(outside), kind) == 0 && session.stats.computed == before_reuse + 1,
          "changing only the outer source reuses both included regions");
    const int expected = mode == ast::Compatibility::clang ? 0 : 1;
    auto inside = pp::preprocess(session, declaration + named, "cache.cppm");
    auto moved = pp::preprocess(session, "module;\n" + named + declaration, "cache.cppm");
    check(std::ranges::count(kinds(inside), kind) == expected && std::ranges::count(kinds(moved), kind) == 0,
          "moving an unchanged cached include across the named declaration changes the diagnostic");
  }
}

void linux_system_includes() {
  pp::Config cfg;
  cfg.target = &ast::x86_64_linux;
  std::string include = "/usr/include";
  auto multiarch = include + "/x86_64-linux-gnu";
  auto darwin = pp::system_dirs(ast::aarch64_darwin);
  check(std::ranges::none_of(darwin, [&](const auto& dir) {
          return dir == include || dir == multiarch || dir.ends_with("/resources/linux/include");
        }),
        "Darwin does not search Linux's include directories");
  if (pp::native_target != cfg.target) {
    auto linux_dirs = pp::system_dirs(*cfg.target);
    check(!std::ranges::contains(linux_dirs, include) && !std::ranges::contains(linux_dirs, multiarch),
          "foreign Linux does not search native C include directories");
    return;
  }
  cfg.angle_dirs = {multiarch, "user"};
  cfg.system_from = 2;
  cfg = pp::with_system_dirs(std::move(cfg));
  check(cfg.system_from == 1 && cfg.angle_dirs.front() == "user",
        "an explicit -I for the multiarch directory stays at its system location");

  MemHost h;
  h.files["main.cpp"] = "#include <multiarch.h>\n";
  h.files[multiarch + "/multiarch.h"] = "int multiarch;\n#include_next <multiarch.h>\n";
  h.files[include + "/multiarch.h"] = "int fallback;\n";
  pp::Session s(h, cfg);
  auto p = run(s, h);
  check(p.diags.empty() && text(p.region) == "int multiarch ; int fallback ;",
        "the Linux multiarch header comes first and include_next reaches usr/include");
}

void linux_stddef() {
  pp::Config cfg;
  cfg.target = &ast::x86_64_linux;
  pp::DiskHost host;
  pp::Session s(host, pp::with_system_dirs(std::move(cfg)));
  auto partial = pp::preprocess(s, R"cpp(
#define __need_size_t
#include <stddef.h>
#if defined(__need_size_t) || defined(NULL) || defined(offsetof)
#error size_t request leaked other definitions
#endif
size_t first;
#define __need_NULL
#define __need_wchar_t
#include <stddef.h>
#if defined(__need_NULL) || defined(__need_wchar_t) || !defined(NULL) || defined(offsetof)
#error combined request was not isolated
#endif
void* pointer = NULL;
)cpp", "partial.cpp");
  check(partial.diags.empty() &&
            text(partial.region) == "typedef long unsigned int size_t ; size_t first ; void * pointer = nullptr ;",
        "libycxx's wrapper forwards each partial request to the Linux resource header");

  auto full = pp::preprocess(s, R"cpp(
#define __need_size_t
#include <stddef.h>
#include <cstddef>
#if !defined(NULL) || !defined(offsetof)
#error full stddef.h did not define its macros
#endif
#undef NULL
#define __need_NULL
#include <stddef.h>
#if defined(__need_NULL) || !defined(NULL)
#error a partial stddef.h include must work after the full include
#endif
)cpp", "full.cpp");
  check(full.diags.empty() && text(full.region).contains("} max_align_t ;"),
        "libycxx's full cstddef finds max_align_t after a partial stddef.h include");
}

void explicit_and_relocated_resources() {
  check(pp::resource_include_dir(ast::x86_64_linux, "/opt/ycxx/resources/") == "/opt/ycxx/resources/linux/include",
        "explicit Linux resource_include_dir normalizes trailing slash");
  check(pp::resource_include_dir(ast::aarch64_darwin, "/opt/ycxx/resources/") == "/opt/ycxx/resources/common/include",
        "explicit Darwin resource_include_dir resolves common/include");

  auto linux_dirs = pp::system_dirs(ast::x86_64_linux, {}, true, "/opt/ycxx/resources", "/opt/ycxx/target/include/");
  check(linux_dirs.size() >= 3 && linux_dirs[0] == "/opt/ycxx/target/include" &&
            linux_dirs[1] == "/opt/ycxx/resources/linux/include" &&
            linux_dirs[2] == "/opt/ycxx/resources/common/include",
        "explicit system_dirs places target include before Linux and common resources");

  auto darwin_dirs = pp::system_dirs(ast::aarch64_darwin, {}, false, "/opt/ycxx/resources", "/opt/ycxx/target/include");
  check(!darwin_dirs.empty() && darwin_dirs[0] == "/opt/ycxx/resources/common/include" &&
            !std::ranges::contains(darwin_dirs, std::string_view("/opt/ycxx/target/include")) &&
            !std::ranges::contains(darwin_dirs, std::string_view("/opt/ycxx/resources/linux/include")),
        "explicit system_dirs honors include_libycxx=false and Darwin resource layout");

  check(pp::resource_include_dir(ast::wasm32_unknown, "/opt/ycxx/resources/") == "/opt/ycxx/resources/linux/include" &&
            pp::resource_include_dir(ast::wasm64_wasip1, "/opt/ycxx/resources/") == "/opt/ycxx/resources/linux/include",
        "Wasm resource_include_dir uses linux/include for 32-byte/16-aligned max_align_t");

  auto wasi32_dirs =
      pp::system_dirs(ast::wasm32_wasip1, {}, false, "/opt/ycxx/resources", "/opt/ycxx/target/include", "/wasi-sysroot");
  check(wasi32_dirs == std::vector<std::string>{"/opt/ycxx/resources/linux/include",
                                                "/opt/ycxx/resources/common/include",
                                                "/wasi-sysroot/include/wasm32-wasip1", "/wasi-sysroot/include"},
        "wasm32-wasip1 system_dirs resolves resource headers and WASI sysroot include/<multiarch> + include");

  auto wasi64_dirs =
      pp::system_dirs(ast::wasm64_wasip1, {}, false, "/opt/ycxx/resources", "/opt/ycxx/target/include", "/wasi-sysroot");
  check(wasi64_dirs == std::vector<std::string>{"/opt/ycxx/resources/linux/include",
                                                "/opt/ycxx/resources/common/include",
                                                "/wasi-sysroot/include/wasm64-wasip1", "/wasi-sysroot/include"},
        "wasm64-wasip1 system_dirs resolves resource headers and WASI sysroot include/<multiarch> + include");

  auto wasm32_no_sysroot = pp::system_dirs(ast::wasm32_unknown, {}, false, "/opt/ycxx/resources", "/opt/ycxx/target/include");
  check(wasm32_no_sysroot ==
            std::vector<std::string>{"/opt/ycxx/resources/linux/include", "/opt/ycxx/resources/common/include"},
        "freestanding Wasm without --sysroot never adds host /usr/include");

  pp::Config cfg;
  cfg.target = &ast::x86_64_linux;
  cfg.resource_dir = "sdk/resources";
  cfg.target_include_dir = "sdk/target/include";
  cfg.angle_dirs = {"/work/sdk/resources/linux/include", "/work/user"};
  cfg.system_from = 2;
  cfg = pp::with_system_dirs(std::move(cfg), "/work");
  check(cfg.resource_dir.empty() && cfg.target_include_dir.empty(),
        "with_system_dirs consumes explicit resource_dir and target_include_dir");
  check(cfg.system_from == 1 && cfg.angle_dirs.size() >= 4 && cfg.angle_dirs[0] == "/work/user" &&
            cfg.angle_dirs[1] == "/work/sdk/target/include" &&
            cfg.angle_dirs[2] == "/work/sdk/resources/linux/include" &&
            cfg.angle_dirs[3] == "/work/sdk/resources/common/include",
        "with_system_dirs normalizes relative overrides against cwd and deduplicates -I");

  MemHost h;
  h.files["/work/sdk/target/include/stddef.h"] = "#define FROM_EXPLICIT_TARGET 1\n#include_next <stddef.h>\n";
  h.files["/work/sdk/resources/linux/include/stddef.h"] = "#define FROM_EXPLICIT_LINUX_RES 1\ntypedef unsigned long size_t;\n";
  h.files["/work/sdk/resources/common/include/stdarg.h"] = "#define FROM_EXPLICIT_COMMON_RES 1\n";
  h.files["main.cpp"] =
      "#include <stddef.h>\n#include <stdarg.h>\n"
      "int ok = FROM_EXPLICIT_TARGET + FROM_EXPLICIT_LINUX_RES + FROM_EXPLICIT_COMMON_RES;\nsize_t n;\n";
  pp::Session s(h, cfg);
  auto p = run(s, h);
  check(p.diags.empty() && text(p.region) == "typedef unsigned long size_t ; int ok = 1 + 1 + 1 ; size_t n ;",
        "explicit resource_dir and target_include_dir resolve stddef.h and stdarg.h");

  pp::Config nostd;
  nostd.target = &ast::x86_64_linux;
  nostd.nostdinc = true;
  nostd.resource_dir = "/opt/ycxx/resources";
  nostd.target_include_dir = "/opt/ycxx/target/include";
  nostd = pp::with_system_dirs(std::move(nostd));
  check(nostd.angle_dirs.empty() && nostd.resource_dir.empty() && nostd.target_include_dir.empty(),
        "-nostdinc omits explicit resource_dir and target_include_dir too");

  pp::Config nostdxx;
  nostdxx.target = &ast::x86_64_linux;
  nostdxx.nostdincxx = true;
  nostdxx.resource_dir = "/opt/ycxx/resources";
  nostdxx.target_include_dir = "/opt/ycxx/target/include";
  nostdxx = pp::with_system_dirs(std::move(nostdxx));
  check(nostdxx.resource_dir.empty() && nostdxx.target_include_dir.empty() &&
            !std::ranges::contains(nostdxx.angle_dirs, std::string_view("/opt/ycxx/target/include")) &&
            std::ranges::contains(nostdxx.angle_dirs, std::string_view("/opt/ycxx/resources/linux/include")),
        "-nostdinc++ omits target_include_dir while keeping explicit resource_dir");
}

void source_target() {
  for (auto target : {&ast::aarch64_darwin, &ast::x86_64_linux, &ast::aarch64_linux,
                      &ast::wasm32_unknown, &ast::wasm32_wasip1, &ast::wasm64_unknown, &ast::wasm64_wasip1}) {
    pp::Source source{"main.cpp", {}, {}};
    source.config.target = target;
    engine::Sink bytes;
    engine::serialize(bytes, source);
    engine::Source in(bytes.bytes());
    auto restored = engine::deserialize<pp::Source>(in);
    check(!in.failed() && in.done() && restored.config.target == target,
          "a saved preprocessor source preserves its target");
  }
}

void c23_object_macro_spacing() {
  // N3096 6.10.4p3 and N3220 6.10.5p3.
  constexpr std::string_view source = R"c(#define DIRECT+2
#define SPLICED\
+3
#define COMMENT/**/+4
#define SPACED \
+5
#define CALL(argument) +argument
#define EMPTY
DIRECT SPLICED COMMENT SPACED CALL(6) [EMPTY]
)c";
  constexpr auto path = "macro-spacing.h";
  constexpr std::string_view expected = "# 9 \"macro-spacing.h\"\n+2 +3 +4 +5 +6 []\n";
  MemHost host;
  for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = profile;
    pp::Session c(host, config);
    const auto [out, reports] = pp::preprocess_to_text(c, source, path);
    const auto at = [&](const pp::TextDiagnostic& report, std::string_view spelling) {
      return report.kind == lex::LexDiag::c23_macro_name_spacing &&
             report.message.file == path && report.primary.offset == source.find(spelling);
    };
    const bool gcc = profile == ast::Compatibility::gcc;
    check(reports.size() == 2 && at(reports[0], gcc ? "DIRECT" : "+2") && at(reports[1], gcc ? "SPLICED" : "+3"),
          "only adjacent object-like replacement lists diagnose at the profile's physical byte offsets");
    check(out == expected, "comments, surviving splice whitespace, empty and function-like definitions expand");

    config.standard = lex::SourceStandard::cxx26;
    pp::Session cpp(host, config);
    const auto [control, control_reports] = pp::preprocess_to_text(cpp, source, path);
    check(control_reports.empty() && control == out, "C++ preserves the expansion and emits no spacing diagnostic");
  }
}

void object_like() {
  MemHost h;
  pp::Session s(h);
  auto pre = [&](std::string src) {
    h.files["main.cpp"] = std::move(src);
    return run(s, h);
  };
  check(text(pre("#define N 42\n#define M N + N\nint a = M;\n").region) == "int a = 42 + 42 ;", "replacement and rescanning");
  // [cpp.rescan]/2: a macro's own name is not replaced again, here or later.
  check(text(pre("#define A B\n#define B A\nA B\n#define S S + 1\nS\n").region) == "A B S + 1", "self-reference");
  check(text(pre("#define E\na E b\n").region) == "a b", "an empty replacement");
  check(text(pre("#define X 1\n#undef X\n#undef Y\nX\n").region) == "X", "#undef");
  auto redef = pre("#define R 1 + 2\n#define R 1  +  2\n#define R 1+2\n");
  check(kinds(redef) == std::vector{lex::LexDiag::macro_redefined}, "redefinition compares whitespace by presence");
  check(redef.diags[0].offset == 42, "located at the name");
  check(kinds(pre("#define\n#define 1\n#define defined\n#undef\n")) ==
            std::vector{lex::LexDiag::macro_name_missing, lex::LexDiag::macro_name_not_identifier,
                        lex::LexDiag::macro_name_defined, lex::LexDiag::macro_name_missing},
        "macro names");
  // The token keeps its definition's location, inside an expansion whose site is the use.
  auto loc = pre("#define V value\nint V;\n");
  const pp::Region& r = loc.region;
  check(r.locs[1].offset == 10 && r.locs[1].expansion == 1, "a replacement token is spelled in the definition");
  check(r.expansions[1].site_offset == 20 && r.expansions[1].definition_offset == 8 && r.name(r.tokens[1]) == "value",
        "its expansion");
  check(r.site(1).offset == 20, "its site");
}

void function_like() {
  MemHost h;
  pp::Session s(h);
  auto pre = [&](std::string src) {
    h.files["main.cpp"] = std::move(src);
    return run(s, h);
  };
  // [cpp.rescan]/2's example: f(2)(9) is 2*9*g.
  check(text(pre("#define f(a) a*g\n#define g(a) f(a)\nf(2)(9)\n").region) == "2 * 9 * g", "rescanning");
  check(text(pre("#define F(...) f(0 __VA_OPT__(,) __VA_ARGS__)\nF(a, b) F()\n").region) == "f ( 0 , a , b ) f ( 0 )",
        "__VA_OPT__");
  check(text(pre("#define t(x,y,z) x ## y ## z\nt(1,2,3) t(,4,5) t(,,)\n").region) == "123 45", "placemarkers");
  check(text(pre("#define S(x) #x\nS( a  \"b\\n\" ) S()\n").region) == "\"a \\\"b\\\\n\\\"\" \"\"", "stringizing");
  check(text(pre("#define F(a) a\nF\n+ F\n(1)\n").region) == "F + 1", "a name without ( is left alone");
  // An argument's tokens keep their spelling, in an argument expansion whose site leads to the
  // invocation's.
  auto loc = pre("#define ID(x) [x]\nint a = ID(v);\n");
  const pp::Region& r = loc.region;
  std::size_t v = 4;  // int a = [ v ] ;
  check(r.name(r.tokens[v]) == "v" && r.locs[v].offset == 29, "an argument token's spelling");
  check(r.expansions[r.locs[v].expansion].kind == pp::ExpansionKind::argument && r.site(v).offset == 26,
        "its expansion and site");
  check(kinds(pre("#define P(a,b) a##b\nP(/,/)\n")) == std::vector{lex::LexDiag::paste_invalid}, "an invalid paste");
  check(kinds(pre("#define J(a,b) a b\nJ(1) J(1,2,3)\n")) ==
            std::vector{lex::LexDiag::too_few_arguments, lex::LexDiag::too_many_arguments},
        "argument counts");
  // Found by review: an argument is replaced once, however often it is used ([cpp.subst]/1).
  check(kinds(pre("#define g(a) a\n#define F(...) __VA_OPT__(x) __VA_ARGS__ __VA_ARGS__\nF(g(1,2))\n")) ==
            std::vector{lex::LexDiag::too_many_arguments},
        "an argument replaced once");
  // A directive ends the search for `(`.
  check(text(pre("#define f(x) [x]\na f\n#undef f\n(1) b\n").region) == "a f ( 1 ) b", "a directive before (");
  check(kinds(pre("#define f(x) x\nf(1\n#include \"x.h\"\n)\n")) == std::vector{lex::LexDiag::directive_in_arguments},
        "#include in arguments");
  // Stringizing a raw string written across lines, and an invalid result.
  check(text(pre("#define s(x) #x\ns(R\"(a\nb)\")\n").region) == "\"R\\\"(a\\nb)\\\"\"", "a raw string stringized");
  check(kinds(pre("#define s(x) #x\ns(\\)\n")) == std::vector{lex::LexDiag::stringize_invalid}, "an invalid stringizing");
  check(kinds(pre("#define F(__VA_OPT__, ...)\n")) == std::vector{lex::LexDiag::macro_param_expected}, "__VA_OPT__ is no parameter");
  // A header's invocation of a macro the includer defines is reused where an equal definition is
  // elsewhere.
  h.files["use.h"] = "int u = TWICE(3);\n";
  h.files["a.cpp"] = "#define TWICE(x) ((x) * 2)\n#include \"use.h\"\n";
  h.files["b.cpp"] = "\n\n#define TWICE(x) ((x) * 2)\n#include \"use.h\"\n";
  run(s, h, "a.cpp");
  auto computed = s.stats.computed;
  auto b = run(s, h, "b.cpp");
  check(s.stats.computed == computed + 1 && text(b.region) == "int u = ( ( 3 ) * 2 ) ;", "a header reused across TUs");
  check(b.region.expansions[1].definition_offset == 10 && b.region.file_names[b.region.expansions[1].definition_file] == "b.cpp",
        "its expansion bound to this TU's definition");
}

void expansion_names() {
  MemHost h;
  pp::Session s(h);
  // A paste record carries raw spelling ID 0. Give that ID a known spelling before preprocessing.
  check(s.spellings.name("paste_name_zero") == 0, "the paste spelling occupies session ID zero");
  auto p = pp::preprocess(s, R"cpp(#define JOIN(left, right) left ## right
#define A_INNER() shared
#define Z_OUTER() A_INNER()
#define present() shared
#define _unit() shared

head 7_unit
Z_OUTER() Z_OUTER()
present present()
JOIN(pas, ted)
_unit()
)cpp", "expansion-names.cpp");
  const pp::Region& r = p.region;
  check(p.diags.empty() && text(r) == "head 7_unit shared shared present shared pasted shared", "expanded tokens in order");
  check(r.names == std::vector<std::string>{"head", "_unit", "shared", "present", "pasted", "Z_OUTER", "A_INNER", "JOIN", "paste_name_zero"},
        "token spellings precede expansion-only names in first-seen order");
  check(std::ranges::equal(r.tokens, std::array<pp::u32, 9>{0, 0, 2, 2, 3, 2, 4, 2, 0}, {}, &pp::Tok::payload),
        "tokens keep their payloads");
  check(r.literals.size() == 1 && r.literals[0].value == 7 && r.literals[0].ud_suffix == 1,
        "the cooked suffix keeps its name ID");

  using enum pp::ExpansionKind;
  const std::vector<pp::Expansion> expansions{
      {},
      // Kind, name, parent, site file and offset, definition file and offset, operands.
      {function, 5, 0, 0, 154, 0, 73, 163},
      {function, 6, 1, 0, 83, 0, 48, 155},
      {function, 5, 0, 0, 164, 0, 73, 173},
      {function, 6, 3, 0, 83, 0, 48, 165},
      {function, 3, 0, 0, 182, 0, 101, 191},
      {function, 7, 0, 0, 192, 0, 8, 206},
      {argument, 7, 6, 0, 26, 0, 8, 0, 1},
      {argument, 7, 6, 0, 34, 0, 8, 1, 1},
      {paste, 8, 7, 0, 197, 0, 202},
      {function, 1, 0, 0, 207, 0, 126, 214},
  };
  check(r.expansions == expansions, "expansion names, sentinel and provenance");
  check(r.locs == std::vector<pp::TokLoc>{{0, 0, 142}, {0, 0, 147}, {0, 2, 58}, {0, 4, 58}, {0, 0, 174},
                                         {0, 5, 111}, {0, 9, 197}, {0, 10, 134}, {0, 0, 215}},
        "tokens keep their spelling locations and expansion links");
}

// The questions a region asks of its entry state.
void traces() {
  MemHost h;
  h.files["h.h"] = "#define LOCAL 1\nint v = LOCAL + OUTER + Z;\n#undef Z\nint w = Z;\n";
  h.files["main.cpp"] = "#define Z 3\n#include \"h.h\"\n";
  pp::Session s(h);
  auto p = run(s, h);
  check(text(p.region) == "int v = 1 + OUTER + 3 ; int w = Z ;", "the header's text");
  auto fid = s.files.id("h.h");
  const std::shared_ptr<const pp::FileRegion>* header = nullptr;
  for (const auto& [key, entries] : s.cache)
    if (key.file == fid) header = &entries.front();
  check(header != nullptr, "the header's region is cached");
  if (!header) return;
  std::set<std::string> asked;
  for (const pp::Question& q : (*header)->trace)
    if (q.ask == pp::Ask::macro) asked.emplace(s.spellings.name(q.a));
  // Answered at entry: `int`, `v`, `OUTER`, `Z`, `w`, and LOCAL's absence (a redefinition would be
  // diagnosed). LOCAL's use and Z's after its #undef are the header's own.
  check(asked == std::set<std::string>{"LOCAL", "int", "v", "OUTER", "Z", "w"}, "macro questions are the entry state's");
  check((*header)->delta.size() == 2, "the delta: LOCAL defined, Z undefined");
}

// §B9's example: a header expands differently where its entry state differs, and is reused where
// it does not.
void reuse() {
  MemHost h;
  h.files["b.h"] = "int v = Z;\n";
  h.files["one.cpp"] = "#define Z 1\n#include \"b.h\"\n";
  h.files["two.cpp"] = "#define Z 2\n#include \"b.h\"\n";
  h.files["three.cpp"] = "#define Z 1\n#define Unrelated\n#include \"b.h\"\n";
  pp::Session s(h);
  check(text(run(s, h, "one.cpp").region) == "int v = 1 ;", "TU one");
  check(text(run(s, h, "two.cpp").region) == "int v = 2 ;", "TU two");
  check(s.stats.computed == 5 && s.stats.reused == 1, "b.h computed again for another Z");
  check(text(run(s, h, "three.cpp").region) == "int v = 1 ;", "TU three");
  check(s.stats.computed == 6 && s.stats.reused == 3, "b.h reused: its trace verifies");
  // The same TU again reuses the main file's region, and with it the tree.
  run(s, h, "one.cpp");
  check(s.stats.computed == 6 && s.stats.reused == 5, "a TU unchanged is reused whole");
  // A macro defined by a reused header is defined after it.
  h.files["def.h"] = "#define D 4\n";
  h.files["four.cpp"] = "#include \"def.h\"\nint d = D;\n";
  h.files["five.cpp"] = "#include \"def.h\"\nint e = D;\n";
  run(s, h, "four.cpp");
  check(text(run(s, h, "five.cpp").region) == "int e = 4 ;", "a reused region's delta applies");
}

// Conditionals, the guard summary and the counter.
void conditionals() {
  MemHost h;
  pp::Session s(h);
  auto pre = [&](std::string src) {
    h.files["main.cpp"] = std::move(src);
    return run(s, h);
  };
  check(text(pre("#if 1 + 1 == 2 && defined(__cplusplus)\na\n#elif 1/0\nb\n#else\nc\n#endif\n").region) == "a", "#if");
  check(text(pre("#if 0\n#bogus\n#if 1\nno\n#endif\n#elifdef __LINE__\nyes\n#endif\n").region) == "yes", "skipped groups");
  check(kinds(pre("#if 0\n'x\n#endif\n")) == std::vector{lex::LexDiag::unterminated_char}, "lexed all the same");
  check(kinds(pre("#if 1\n#else\n#else\n#endif\n#endif\n#if 1\n")) ==
            std::vector{lex::LexDiag::cond_else_after_else, lex::LexDiag::cond_endif_without_if, lex::LexDiag::cond_unterminated},
        "mismatched conditionals");
  check(text(pre("#if -1 < 0u\nno\n#else\nyes\n#endif\n#if 0 && 1/0\n#endif\n").region) == "yes", "unsigned, short-circuit");
  // A guarded header included again is an empty region with one question.
  h.files["g.h"] = "// guard\n#ifndef G\n#define G\nint g;\n#endif\n";
  pre("#include \"g.h\"\n");
  auto before = s.stats;
  auto twice = pre("#include \"g.h\"\n#include \"g.h\"\n");
  check(text(twice.region) == "int g ;" && s.stats.computed == before.computed + 1, "a guarded header, read once");
  // `#ifdef` asks whether, not what: a different definition of the name does not matter.
  h.files["d.h"] = "#ifdef D\nint d;\n#endif\n";
  pre("#define D 1\n#include \"d.h\"\n");
  auto c = s.stats.computed;
  check(text(pre("#define D 2\n#include \"d.h\"\n").region) == "int d ;" && s.stats.computed == c + 1, "defined(D) only");
  // __COUNTER__ continues across a reused region.
  h.files["c.h"] = "int a = __COUNTER__;\n";
  check(text(pre("#include \"c.h\"\n#include \"c.h\"\nint b = __COUNTER__;\n").region) == "int a = 0 ; int a = 1 ; int b = 2 ;",
        "the counter");
  check(text(pre("int z = __COUNTER__;\n#include \"c.h\"\n").region) == "int z = 0 ; int a = 1 ;", "a region's counter question");
  // Found by review: a directive outside the guarded group makes the file unguarded, and so does
  // a diagnostic its skipping would repeat.
  h.files["g1.h"] = "#ifndef G1\n#define G1\nint g1;\n#endif\n#define AFTER 42\n";
  check(text(pre("#include \"g1.h\"\n#undef AFTER\n#include \"g1.h\"\nAFTER\n").region) == "int g1 ; 42", "not a guard");
  h.files["g4.h"] = "#ifndef G4\n#define G4\n#endif extra\n";
  check(kinds(pre("#include \"g4.h\"\n#include \"g4.h\"\n")) ==
            std::vector{lex::LexDiag::extra_tokens, lex::LexDiag::extra_tokens},
        "a guarded file that says something is read again");
  // __LINE__: an argument's own line, or the `)` of the invocation whose replacement made it.
  check(text(pre("#define F(x) x\n#define H(x) x __LINE__\nF(\n__LINE__\n) F(H(\n1\n)\n)\n").region) == "4 1 7",
        "__LINE__ in arguments");
  check(text(pre("#if (1, 2) == 2\nc\n#endif\n").region) == "c", "a comma in parentheses");
  // #line
  auto l = pre("#line 10 \"x.cpp\"\nint a = __LINE__; const char* f = __FILE__;\n#line 1\n#error e\n");
  check(text(l.region) == "int a = 10 ; const char * f = \"x.cpp\" ;", "#line");
  pp::Message m = pp::message(s, s.files.id("main.cpp"), "main.cpp", l.diags.at(0));
  check(l.diags.size() == 1 && m.line == 1 && m.file == "x.cpp", "a diagnostic's presumed location");
}

// N3096 §§5.1.1.2, 6.4.5, 6.10.5 and [lex.string]. The second
// spelling continues a string, but its own physical bytes locate the error.
void string_escape_locations() {
  constexpr std::string_view path = "shared.h";
  constexpr std::string_view spliced = "\"b\\\ncd\\x{41}\\\n\\o{102}\"\n";
  constexpr std::string_view marker = "\n#line 70 \"logical.c\"\n";
  const std::vector<std::uint32_t> expected{'A', 'b', 'c', 'd', 'A', 'B'};
  MemHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  pp::Session c(host, config);
  config.standard = lex::SourceStandard::cxx26;
  pp::Session cpp(host, config);
  const auto decoded = [&](const pp::Preprocessed& p) {
    const auto& r = p.region;
    return p.diags.empty() && r.tokens.size() == 3 && r.tokens[0].kind == Tk::string_lit &&
           r.tokens[1].has(lex::tok_flag::continued) && r.literal(r.tokens[0]).units == expected;
  };
  for (const bool remap : {false, true}) {
    // The first token has no presumed-location adjustment. The second
    // crosses two physical lines after the directive, one per bad escape.
    const auto input = std::format("\"A\"{}{}", remap ? marker : " ", spliced);
    check(decoded(pp::preprocess(cpp, input, path)), "C++ decodes delimited escapes after splicing");
    const auto result = pp::preprocess(c, input, path);
    check(kinds(result) == std::vector{lex::LexDiag::empty_escape, lex::LexDiag::unknown_escape},
          "C uses its own escape grammar in continued tokens");
    if (result.diags.size() != 2) continue;
    const auto located = [&](std::size_t index, std::string_view escape, unsigned line, unsigned column) {
      const auto& d = result.diags[index];
      const auto m = pp::message(c, c.files.id(path), path, d);
      check(d.offset == input.find(escape) && m.column == column && m.line == line &&
            m.file == (remap ? "logical.c" : path), "diagnose the physical backslash on the presumed line");
    };
    located(0, R"(\x{41})", remap ? 71 : 2, 3);
    located(1, R"(\o{102})", remap ? 72 : 3, 1);
    auto repaired = input;
    repaired.replace(input.find(R"(\o{102})"), 7, R"(\102)");
    repaired.replace(input.find(R"(\x{41})"), 6, R"(\x41)");
    check(decoded(pp::preprocess(c, repaired, path)), "a C escape restores the same bytes in the resident session");
  }
}

void c_directive_comma() {
  using lex::LexDiag;
  MemHost host;
  host.files["bytes.bin"] = "A";
  pp::Config config;
  config.standard = lex::SourceStandard::c23;

  // N3096 §§6.6/3, 6.10.1/13 and 6.10.3.2/3.
  struct Rejection {
    std::string_view input;
    std::string_view location;
    std::string_view peer_text = "selected";
  };
  constexpr std::array rejected{
      Rejection{"#if (0, 1)\nselected\n#endif\n", ","},
      Rejection{"#if 1 ? 0, 1 : 0\nselected\n#endif\n", ","},
      Rejection{"#if 0\n#elif 1 && (0, 1)\nselected\n#endif\n", ","},
      Rejection{"#define PAIR (0, 1)\n#if PAIR\nselected\n#endif\n", "PAIR"},
      Rejection{"#embed \"bytes.bin\" limit((0, 1))\n", ",", "65"},
      Rejection{"#if __has_embed(\"bytes.bin\" limit((0, 1)))\nselected\n#endif\n", ","},
  };
  constexpr std::string_view accepted =
      "#define SECOND(a, b) b\n"
      "#if (1 || (0, 1)) && (0 ? 0, 1 : 1) && SECOND(0, 1)\n"
      "selected\n"
      "#elif (0, 1)\n"
      "skipped\n"
      "#endif\n"
      "#embed \"bytes.bin\" limit(0 ? 0, 1 : 1)\n";
  const auto payload = [](std::string_view output) {
    std::string value;
    for (const auto part : output | std::views::split('\n')) {
      const std::string_view line(part.begin(), part.end());
      if (line.empty() || line.starts_with("# ")) continue;
      if (!value.empty()) value += ' ';
      value += line;
    }
    return value;
  };

  host.files["main.c"] =
      "#include \"gate.h\"\n"
      "#if TAKE && (0, 1)\n"
      "selected\n"
      "#else\n"
      "fallback\n"
      "#endif\n";
  for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    config.compatibility = profile;
    const bool intrinsic = profile == ast::Compatibility::spec;
    const auto expected = intrinsic ? LexDiag::cond_c23_evaluated_comma : LexDiag::cond_c23_evaluated_comma_extension;
    const auto diagnoses_comma = [&](const std::vector<pp::TextDiagnostic>& reports, std::string_view path,
                                    std::size_t offset) {
      return reports.size() == 1 && reports.front().kind == expected &&
             reports.front().primary.offset == offset && reports.front().message.file == path &&
             reports.front().message.error == intrinsic &&
             reports.front().message.warning == (intrinsic ? lex::Warning::uncontrolled : lex::Warning::pedantic);
    };

    pp::Session warm(host, config);
    for (const auto& test : rejected) {
      const auto [output, reports] = pp::preprocess_to_text(warm, test.input, "condition.c");
      check(diagnoses_comma(reports, "condition.c", test.input.rfind(test.location)) &&
                payload(output) == (intrinsic ? std::string_view{} : test.peer_text),
            "evaluated C commas diagnose the written token or macro use and preserve the peer selection");
    }
    const auto [skipped, skipped_reports] = pp::preprocess_to_text(warm, accepted, "condition.c");
    check(skipped_reports.empty() && payload(skipped) == "selected 65",
          "unevaluated commas, skipped directives and macro argument separators have no diagnostic");
    if (!intrinsic) {
      const auto [ignored, malformed] = pp::preprocess_to_text(warm, "#if (0,)\n#endif\n", "condition.c");
      check(malformed.size() == 1 && malformed.front().kind == LexDiag::cond_bad_token,
            "an absent right operand diagnoses bad syntax without a comma extension warning");
    }

    std::optional<std::string> before;
    for (const bool live : {false, true, false}) {
      host.files["gate.h"] = live ? "#define TAKE 1\n" : "#define TAKE 0\n";
      warm.files.new_generation();
      const auto& input = host.files.at("main.c");
      const auto [resident, reports] = pp::preprocess_to_text(warm, input, "main.c");
      pp::Session cold(host, config);
      const auto [fresh, cold_reports] = pp::preprocess_to_text(cold, input, "main.c");
      check(resident == fresh && payload(resident) == (live && !intrinsic ? "selected" : "fallback"),
            "a header edit changes comma reachability and the selected branch identically cold and resident");
      if (live) {
        check(diagnoses_comma(reports, "main.c", input.find(',')) &&
                  diagnoses_comma(cold_reports, "main.c", input.find(',')) &&
                  reports.front().message.line == 2 && cold_reports.front().message.line == 2,
              "a live, edited condition reports the same physical comma in both sessions");
      } else {
        check(reports.empty() && cold_reports.empty() && (!before || *before == resident),
              "an unevaluated comma is silent and restoring the header restores the original text");
        before = resident;
      }
    }

    auto cpp_config = config;
    cpp_config.standard = lex::SourceStandard::cxx26;
    pp::Session cpp(host, cpp_config);
    const auto [control, control_reports] = pp::preprocess_to_text(cpp, rejected.front().input, "condition.c");
    check(control_reports.empty() && payload(control) == "selected",
          "C++ preserves its parenthesized comma handling on the same path");
  }
}

// What a region's value depends on beyond its trace: whether it is a main file, and how deep it
// is nested (both found by review).
void roots_and_depth() {
  MemHost h;
  h.files["h.cpp"] = "#pragma once\nint h;\n";
  h.files["m.cpp"] = "#include \"h.cpp\"\n#include \"h.cpp\"\nint m;\n";
  pp::Session s(h);
  check(kinds(run(s, h, "h.cpp")) == std::vector{lex::LexDiag::pragma_once_in_main}, "#pragma once in the main file");
  auto m = run(s, h, "m.cpp");
  check(text(m.region) == "int h ; int m ;" && m.diags.empty(), "the same file as a header is another region");

  // A chain of 150 headers fits under the limit of 200 from a main file, but not below 60 more.
  for (int i = 1; i <= 150; ++i) h.files[std::format("c{}.h", i)] = i < 150 ? std::format("#include \"c{}.h\"\n", i + 1) : "int end;\n";
  for (int i = 1; i <= 60; ++i) h.files[std::format("d{}.h", i)] = std::format("#include \"{}.h\"\n", i < 60 ? std::format("d{}", i + 1) : "c1");
  h.files["a.cpp"] = "#include \"c1.h\"\n";
  h.files["b.cpp"] = "#include \"d1.h\"\n";
  check(text(run(s, h, "a.cpp").region) == "int end ;", "a deep chain");
  auto deep = run(s, h, "b.cpp");
  pp::Session cold(h);
  auto fresh = run(cold, h, "b.cpp");
  check(kinds(deep) == std::vector{lex::LexDiag::include_too_deep} && deep.region == fresh.region && deep.diags == fresh.diags,
        "a region is not reused deeper than it fits");
}

// Incremental equals cold (DECISIONS §4.2): after each edit, a session that has seen every earlier
// state gives the same region and diagnostics as a fresh session.
void incremental_equals_cold() {
  std::vector<std::map<std::string, std::string>> states = {
      {{"main.cpp", "#include \"a.h\"\n#include \"b.h\"\nint m = A + B;\n"},
       {"a.h", "#define A 1\n#include \"b.h\"\n"},
       {"b.h", "#pragma once\nint b = A;\n#define B 2\n"}},
      {{"b.h", "#pragma once\nint b = A;\n#define B 3\n"}},
      {{"a.h", "#define A 5\n"}},
      {{"main.cpp", "#define A 0\n#include \"b.h\"\n#include \"a.h\"\nint m = A + B;\n"}},
      {{"a.h", "#include \"b.h\"\n#undef B\n"}},
      {{"b.h", "int b = A;\n#define B A\n"}},
      {{"main.cpp", "#include \"a.h\"\n#include \"a.h\"\nB\n"}},
      {{"c.h", "int c;\n"}, {"a.h", "#include \"c.h\"\n#include \"missing.h\"\n"}},
      {{"missing.h", "int now_here;\n"}},
      {{"main.cpp", "#define F(x) [x A]\n#include \"a.h\"\nF(B) G(1)\n"}, {"a.h", "#define G(y) F(y) #y\n#define A a\n"}},
      {{"a.h", "#define G(y) F(y)##y\n#define A b\n"}},
      {{"main.cpp", "#define F(...) <__VA_OPT__(x) __VA_ARGS__>\n#include \"a.h\"\nF() F(1) G(2)\n"}},
      {{"main.cpp", "#include \"g.h\"\n#include \"g.h\"\n#define G2\n#include \"g.h\"\nint m = __COUNTER__;\n"},
       {"g.h", "#ifndef G2\n#define G2\nint g = __COUNTER__;\n#endif\n"}},
      {{"g.h", "#ifndef G3\n#define G3\nint g = __COUNTER__ + __LINE__;\n#endif\n#if defined(G2) && __has_include(\"c.h\")\nint c;\n#endif\n"}},
      {{"c.h", "int c2;\n"}},
      {{"main.cpp", "#define G3\n#include \"g.h\"\n#undef G3\n#include \"g.h\"\n#line 7 \"n.cpp\"\nconst char* f = __FILE__;\n"}},
  };
  MemHost warm_host;
  pp::Session warm(warm_host);
  int step = 0;
  for (const auto& edit : states) {
    for (const auto& [path, text] : edit) warm_host.files[path] = text;
    warm.files.new_generation();
    auto inc = run(warm, warm_host);
    MemHost cold_host;
    cold_host.files = warm_host.files;
    pp::Session cold(cold_host);
    auto fresh = run(cold, cold_host);
    check(inc.region == fresh.region && inc.diags == fresh.diags, std::format("state {}: incremental equals cold", step));
    ++step;
  }
  check(warm.stats.reused > 0, "the warm session reused regions");
}

// A resource-only edit must invalidate a cached embed and a separately cached probe.
void embed_resources() {
  MemHost host;
  host.files["main.cpp"] = "#include \"data.h\"\n#include \"probe.h\"\n";
  host.files["data.h"] = "#embed \"data.bin\" if_empty(empty)\n";
  host.files["probe.h"] = R"cpp(
#if __has_embed("data.bin") == __STDC_EMBED_FOUND__
found
#elif __has_embed("data.bin") == __STDC_EMBED_EMPTY__
zero
#else
missing
#endif
)cpp";
  pp::Session warm(host);
  auto check_state = [&](std::string_view expected) {
    warm.files.new_generation();
    auto result = run(warm, host);
    pp::Session cold(host);
    auto fresh = run(cold, host);
    check(text(result.region) == expected, "resource bytes and availability reflect the current generation");
    check(result.region == fresh.region && result.diags == fresh.diags, "embed incremental equals cold");
    return result;
  };

  host.files["data.bin"] = std::string("\0\xff", 2);
  auto nonempty = check_state("0 , 255 found");
  const auto& r = nonempty.region;
  check(r.locs[0].expansion != 0 &&
            r.expansions[r.locs[0].expansion].kind == pp::ExpansionKind::embed &&
            r.files[r.expansions[r.locs[0].expansion].definition_file] == "data.bin" &&
            r.files[r.site(0).file] == "data.h",
        "the emitted byte refers to the directive and its resource");
  host.files["data.bin"] = "BC";
  check_state("66 , 67 found");
  host.files["data.bin"].clear();
  check_state("empty zero");
  host.files.erase("data.bin");
  check(kinds(check_state("missing")) == std::vector{lex::LexDiag::embed_not_found}, "a removed resource is diagnosed");
  host.files["data.bin"] = "D";
  check_state("68 found");
  pp::Config config;
  config.angle_dirs = {"."};
  pp::Session angles(host, config);
  auto macro_angle = pp::preprocess(angles, R"cpp(
#define PATH data.bin
#define PROBE __has_embed
#define OPEN (
#define CLOSE )
#if PROBE OPEN <PATH> CLOSE == __STDC_EMBED_FOUND__
yes
#endif
#define INDEX offset
#embed "data.bin" INDEX(defined(PATH)) if_empty(empty)
)cpp", "angle.cpp");
  check(macro_angle.diags.empty() && text(macro_angle.region) == "yes empty",
        "probe delimiters and an angle operand can come from macros, and offset evaluates defined");

  auto invalid = pp::preprocess(warm, R"cpp(
#define prefix suffix
#embed "data.bin" prefix(, 0)
)cpp", "invalid.cpp");
  check(kinds(invalid) == std::vector{lex::LexDiag::embed_parameter_macro},
        "a standard parameter name used as a macro is diagnosed before replacement");

  auto contextual = pp::preprocess(angles, R"cpp(
#if 0
#embed <unused/*name>
#endif
#embed "data.bin" limit(__has_include(<missing)header>)) if_empty(17)
)cpp", "contextual.cpp");
  check(contextual.diags.empty() && text(contextual.region) == "17",
        "contextual header names preserve lexer state and are opaque to operator delimiters");

  host.files["present.h"] = "";
  host.files["data.bin"] = std::string("\0\xff", 2);
  warm.files.new_generation();
  auto [printed, diagnostics] = pp::preprocess_to_text(warm, R"cpp(int data[] = {
#embed "data.bin" limit(1 + __has_include("present.h"))
};
)cpp", "print.cpp");
  check(diagnostics.empty() && printed == "# 1 \"print.cpp\"\nint data[] = {0, 255 };\n", "embed -E follows Clang's byte spacing");
}

void c_embed_macro_rescanning() {
  // N3096 6.10.1p5,7,13 and 6.10.3.2p3-4. N3220 6.10.2p5,7,13 and 6.10.4.2p3-4.
  constexpr std::string_view macros = R"c(#define prefix(amount) ((amount) + 1)
#define suffix 1
#define STEP 1
unsigned char regular[] = {
#embed "inputs/resource.bin" limit(((prefix(STEP)) + suffix))
};
unsigned char alternate[] = {
#embed "inputs/resource.bin" __limit__(((prefix(STEP)) - suffix))
};
#if __has_embed("inputs/resource.bin" limit(((prefix(STEP)) + suffix))) != __STDC_EMBED_FOUND__
#error regular limit
#endif
#if __has_embed("inputs/resource.bin" __limit__(((prefix(0)) - suffix))) != __STDC_EMBED_EMPTY__
#error alternate zero limit
#endif
int macros_ok;
)c";
  constexpr std::string_view macros_text =
      "# 4 \"macros.c\"\n"
      "unsigned char regular[] = {3, 17, 43 };\n\n\n"
      "unsigned char alternate[] = {3 };\n"
      "# 16 \"macros.c\"\n"
      "int macros_ok;\n";
  constexpr std::string_view rescanning = R"c(#define prefix 2
#define COUNT prefix
#define OPEN_LIMIT(kind) kind(
unsigned char wrapped[] = {
#embed "inputs/resource.bin" OPEN_LIMIT(limit) COUNT)
};
#if __has_embed("inputs/resource.bin" OPEN_LIMIT(__limit__) (COUNT - 2))) != __STDC_EMBED_EMPTY__
#error wrapped zero limit
#endif
#undef prefix
#define prefix "inputs/resource.bin"
#define limit suffix
#define LABEL limit
unsigned char computed[] = {
#embed prefix LABEL(, 99)
};
#if __has_embed(prefix limit(, 99)) != __STDC_EMBED_FOUND__
#error computed resource
#endif
#undef limit
#define PROBE_ARGS(path) path __limit__(0)
#if __has_embed(PROBE_ARGS(prefix)) != __STDC_EMBED_EMPTY__
#error wrapped computed probe
#endif
int rescanning_ok;
)c";
  constexpr std::string_view rescanning_text =
      "# 4 \"rescanning.c\"\n"
      "unsigned char wrapped[] = {3, 17 };\n"
      "# 14 \"rescanning.c\"\n"
      "unsigned char computed[] = {3, 17, 43, 61, 97 , 99};\n"
      "# 25 \"rescanning.c\"\n"
      "int rescanning_ok;\n";
  constexpr std::string_view macro_guard = R"c(#define prefix suffix
#embed "inputs/resource.bin" prefix(, 99)
int recovered;
)c";
  constexpr std::string_view probe_guard = R"c(#define prefix 1
#if __has_embed("inputs/resource.bin" limit(prefix))
int continued;
#endif
int recovered;
)c";
  MemHost host;
  host.files["inputs/resource.bin"] = "\003\021+=a";
  for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = profile;
    pp::Session c(host, config);
    const auto [balanced, balanced_reports] = pp::preprocess_to_text(c, macros, "macros.c");
    check(balanced_reports.empty() && balanced == macros_text,
          "C embed arguments rescan macros at nested depth for both standard spellings");
    const auto [rescanned, rescanned_reports] = pp::preprocess_to_text(c, rescanning, "rescanning.c");
    check(rescanned_reports.empty() && rescanned == rescanning_text,
          "C embed operands rescan computed resources, generated labels and generated parentheses");

    config.standard = lex::SourceStandard::cxx26;
    pp::Session cpp(host, config);
    const auto [recovered, reports] = pp::preprocess_to_text(cpp, macro_guard, "macro-guard.cpp");
    check(reports.size() == 1 && reports.front().kind == lex::LexDiag::embed_parameter_macro &&
              reports.front().primary.offset == macro_guard.rfind("prefix") &&
              recovered == "# 3 \"macro-guard.cpp\"\nint recovered;\n",
          "C++ still diagnoses a macro with a standard embed parameter name in a directive");
    const auto [continued, probe_reports] = pp::preprocess_to_text(cpp, probe_guard, "probe-guard.cpp");
    check(probe_reports.size() == 1 && probe_reports.front().kind == lex::LexDiag::embed_parameter_macro &&
              probe_reports.front().primary.offset == probe_guard.rfind("prefix") &&
              continued == "# 3 \"probe-guard.cpp\"\nint continued;\n\nint recovered;\n",
          "C++ still diagnoses a macro with a standard embed parameter name in a probe");
  }
}

void c_embed_parameter_spellings() {
  // N3096 6.10p5 and 6.10.3.2-5. N3220 6.10p5 and 6.10.4.2-5.
  constexpr std::string_view spellings = R"c(#if __has_embed("inputs/resource.bin" __limit__(2) __prefix__(11,) __suffix__(,22) __if_empty__(33)) != __STDC_EMBED_FOUND__
#error alternate nonempty
#endif
#if __has_embed("inputs/resource.bin" __limit__(0) __prefix__(44,) __suffix__(,55) __if_empty__(66,77)) != __STDC_EMBED_EMPTY__
#error alternate empty
#endif
unsigned char spelled_nonempty[] = {
#embed "inputs/resource.bin" __limit__(2) __prefix__(11,) __suffix__(,22) __if_empty__(33)
};
unsigned char ordinary_nonempty[] = {
#embed "inputs/resource.bin" limit(2) prefix(11,) suffix(,22) if_empty(33)
};
unsigned char spelled_empty[] = {
#embed "inputs/resource.bin" __limit__(0) __prefix__(44,) __suffix__(,55) __if_empty__(66,77)
};
unsigned char ordinary_empty[] = {
#embed "inputs/resource.bin" limit(0) prefix(44,) suffix(,55) if_empty(66,77)
};
)c";
  constexpr std::string_view spellings_text =
      "# 7 \"spellings.c\"\n"
      "unsigned char spelled_nonempty[] = {11,3, 17 ,22};\n\n\n"
      "unsigned char ordinary_nonempty[] = {11,3, 17 ,22};\n\n\n"
      "unsigned char spelled_empty[] = {66,77};\n\n\n"
      "unsigned char ordinary_empty[] = {66,77};\n";
  constexpr std::string_view duplicate = R"c(#embed "inputs/resource.bin" __limit__(1) limit(2)
#if __has_embed("inputs/resource.bin" limit(1) __limit__(2))
int invalid;
#endif
int recovered;
)c";
  constexpr std::string_view paired = R"c(#if __has_embed("inputs/outer.txt" __limit__(__has_embed("inputs/inner.txt"))) == __STDC_EMBED_FOUND__
int paired_probe;
#else
int absent_probe;
#endif
unsigned char paired_bytes[] = {
#embed "inputs/outer.txt" __limit__(__has_embed("inputs/inner.txt")) __if_empty__(0)
};
)c";
  constexpr std::string_view paired_nonempty =
      "# 2 \"paired.c\"\nint paired_probe;\n\n\n\nunsigned char paired_bytes[] = {81 };\n";
  for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    host.files["inputs/resource.bin"] = "\003\021+=a";
    host.files["inputs/outer.txt"] = "QRS";
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = profile;
    pp::Session warm(host, config);
    const auto [standard, standard_reports] = pp::preprocess_to_text(warm, spellings, "spellings.c");
    check(standard_reports.empty() && standard == spellings_text,
          "ordinary and alternate C embed labels give the same nonempty and empty output");
    const auto [recovered, reports] = pp::preprocess_to_text(warm, duplicate, "duplicate.c");
    check(reports.size() == 2 && reports[0].kind == lex::LexDiag::embed_duplicate_parameter &&
              reports[0].primary.offset == duplicate.find("limit(2)") &&
              reports[1].kind == lex::LexDiag::embed_duplicate_parameter &&
              reports[1].primary.offset == duplicate.find("__limit__(2)") &&
              recovered == "# 5 \"duplicate.c\"\nint recovered;\n",
          "plain and alternate spellings collide at the second parameter in directives and probes");

    const auto check_paired = [&](std::string_view expected) {
      warm.files.new_generation();
      pp::Session cold(host, config);
      const auto [resident, warm_reports] = pp::preprocess_to_text(warm, paired, "paired.c");
      const auto [fresh, cold_reports] = pp::preprocess_to_text(cold, paired, "paired.c");
      check(warm_reports.empty() && cold_reports.empty() && resident == expected && fresh == resident,
            "an alternate limit reflects the nested resource in resident and cold text");
    };
    host.files["inputs/inner.txt"] = "Z";
    check_paired(paired_nonempty);
    host.files["inputs/inner.txt"].clear();
    check_paired("# 2 \"paired.c\"\nint paired_probe;\n\n\n\nunsigned char paired_bytes[] = {81, 82 };\n");
    host.files.erase("inputs/inner.txt");
    check_paired("# 4 \"paired.c\"\nint absent_probe;\n\nunsigned char paired_bytes[] = {0};\n");
    host.files["inputs/inner.txt"] = "Z";
    check_paired(paired_nonempty);
  }
}

void c_embed_offset_profiles() {
  using ast::Compatibility;
  MemHost host;
  host.files["inputs/resource.bin"] = "\003\021+=a";
  for (auto profile : {Compatibility::spec, Compatibility::gcc, Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = profile;
    pp::Session c(host, config);
    for (std::string_view spelling : {"offset", "__offset__"}) {
      const auto source = std::format(R"c(#if __has_embed("inputs/resource.bin" {}(1)) != __STDC_EMBED_NOT_FOUND__
#error bare offset must be unsupported in C
#endif
#embed "inputs/resource.bin" {}(1) limit(1)
int recovered;
)c", spelling, spelling);
      const auto [recovered, reports] = pp::preprocess_to_text(c, source, "bare-offset.c");
      check(reports.size() == 1 && reports.front().kind == lex::LexDiag::embed_unsupported_parameter &&
                reports.front().primary.offset == source.rfind(spelling) &&
                recovered == "# 5 \"bare-offset.c\"\nint recovered;\n",
            "C rejects a bare offset directive at its label and the probe reports not found");
    }

    const auto check_offset = [](pp::Session& session, std::string_view spelling) {
      const auto source = std::format(R"c(#if __has_embed("inputs/resource.bin" {}(4)) == __STDC_EMBED_FOUND__
unsigned char found[] = {{
#embed "inputs/resource.bin" {}(1) limit(1)
}};
#endif
)c", spelling, spelling);
      const auto [out, reports] = pp::preprocess_to_text(session, source, "offset.input");
      check(reports.empty() && out == "# 2 \"offset.input\"\nunsigned char found[] = {17 };\n",
            "the admitted offset spelling affects both resource availability and the emitted byte");
    };
    if (profile == Compatibility::gcc) {
      check_offset(c, "gnu::offset");
      check_offset(c, "__gnu__::__offset__");
    }
    if (profile == Compatibility::clang) check_offset(c, "clang::offset");
    if (profile == Compatibility::spec) {
      config.standard = lex::SourceStandard::cxx26;
      pp::Session cpp(host, config);
      check_offset(cpp, "offset");
    }
  }
}

void nested_c_embed_resources() {
  // N3096 6.10.1p7,13 and 6.10.3.2p3-4. N3220 6.10.2p7,13 and 6.10.4.2p3-4.
  constexpr std::string_view probe = R"c(#if __has_embed("inputs/outer.txt" limit(\
    __has_embed("inputs/outer.txt" limit(\
        __has_embed("inputs/inner.txt") == __STDC_EMBED_FOUND__)) == __STDC_EMBED_FOUND__)) == __STDC_EMBED_FOUND__
int nested_probe = 1;
#elif __has_embed("inputs/outer.txt" limit((__has_embed("inputs/inner.txt") == __STDC_EMBED_EMPTY__))) == __STDC_EMBED_FOUND__
int nested_probe = 2;
#else
int nested_probe = 0;
#endif
)c";
  constexpr std::string_view bytes = R"c(unsigned char nested_bytes[] = {
#embed "inputs/outer.txt" limit(__has_embed("inputs/inner.txt")) if_empty(0)
};
)c";
  for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    host.files["inputs/outer.txt"] = "QRS";
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = profile;
    pp::Session warm(host, config);
    const auto check_state = [&](unsigned line, unsigned value, std::string_view embedded) {
      warm.files.new_generation();
      pp::Session cold(host, config);
      const auto expected_probe = std::format("# {} \"probe.c\"\nint nested_probe = {};\n", line, value);
      const auto expected_bytes = std::format("# 1 \"bytes.c\"\nunsigned char nested_bytes[] = {{{}}};\n", embedded);
      for (const auto& [source, path, expected] : {
               std::tuple{probe, "probe.c", std::string_view(expected_probe)},
               std::tuple{bytes, "bytes.c", std::string_view(expected_bytes)}}) {
        const auto [resident, reports] = pp::preprocess_to_text(warm, source, path);
        const auto [fresh, cold_reports] = pp::preprocess_to_text(cold, source, path);
        check(reports.empty() && cold_reports.empty() && resident == expected && fresh == resident,
              "nested C probes and emitted bytes follow the inner resource in cold and resident text");
      }
    };
    check_state(8, 0, "0");
    host.files["inputs/inner.txt"] = "";
    check_state(6, 2, "81, 82 ");
    host.files["inputs/inner.txt"] = "Z";
    check_state(4, 1, "81 ");
    host.files.erase("inputs/inner.txt");
    check_state(8, 0, "0");
    check(warm.stats.reused > 0, "the resource mutations use a resident preprocessing session");
  }
}

void nested_c_embed_depth() {
  // N3096 §§6.10.1, 6.10.3.2 and N3220 §§6.10.2, 6.10.4.2. Count active
  // __has_embed operators, not the surrounding directive or limit parentheses.
  const auto probes = [](unsigned count) {
    std::string expression = "__has_embed(\"data.bin\")";
    for (unsigned i = 1; i < count; ++i)
      expression = std::format("__has_embed(\"data.bin\" limit({}))", expression);
    return expression;
  };
  const auto allowed = probes(64);
  const auto excessive = probes(65);
  for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    host.files["data.bin"] = "QR";
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = profile;
    pp::Session session(host, config);
    const auto verify = [&](bool directive) {
      const auto source = directive
          ? std::format("#embed \"data.bin\" limit({}) if_empty(99)\n", allowed)
          : std::format("#if {} == __STDC_EMBED_FOUND__\nint found;\n#endif\n", allowed);
      const auto [output, reports] = pp::preprocess_to_text(session, source, "depth.c");
      check(reports.empty() && output == (directive ? "# 1 \"depth.c\"\n81\n" : "# 2 \"depth.c\"\nint found;\n"),
            "64 simultaneous C embed probes select a nonempty resource and limit the output to one byte");
    };
    for (bool directive : {false, true}) {
      verify(directive);
      const auto failed = directive
          ? std::format("#embed \"data.bin\" limit({}) if_empty(99)\n", excessive)
          : std::format("#if {}\nint leaked;\n#endif\n", excessive);
      const auto source = failed + std::format("#if {} == __STDC_EMBED_FOUND__\nint recovered;\n#endif\n", allowed);
      const auto [output, reports] = pp::preprocess_to_text(session, source, "depth.c");
      check(reports.size() == 1 && reports.front().kind == lex::LexDiag::embed_probe_depth &&
                reports.front().primary.offset == failed.rfind("__has_embed") &&
                output == std::format("# {} \"depth.c\"\nint recovered;\n", directive ? 3 : 5),
            "the 65th probe diagnoses once, emits no fallback and restores the full budget in the same file");
      verify(directive);
    }
  }
}

void nested_c_embed_operand_roles() {
  using lex::LexDiag;
  MemHost host;
  host.files["outer.txt"] = "Q";
  host.files["__has_embed"] = "R";
  constexpr std::string_view nested = R"c(#if __has_embed("outer.txt" limit(__has_embed("outer.txt"))) == __STDC_EMBED_FOUND__
int found;
#else
int recovered;
#endif
)c";
  for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.angle_dirs = {"."};
    config.compatibility = profile;
    pp::Session session(host, config);
    const auto rejects = [&](std::string_view source, std::string_view path, std::size_t offset, LexDiag kind,
                             unsigned recovery_line) {
      const auto [out, diagnostics] = pp::preprocess_to_text(session, source, path);
      check(diagnostics.size() == 1 && diagnostics.front().kind == kind &&
                diagnostics.front().primary.offset == offset && diagnostics.front().message.file == path &&
                out == std::format("# {} \"{}\"\nint recovered;\n", recovery_line, path),
            "a reserved or malformed nested operator reports its location and skips the failed conditional");
    };
    for (std::string_view parameter : {"__has_embed(\"outer.txt\")", "__has_embed::vendor", "vendor::__has_embed",
                                       "suffix(__has_embed(\"outer.txt\"))", "vendor::other(__has_embed(\"outer.txt\"))"}) {
      const auto source = std::format("#if __has_embed(\"outer.txt\" {})\nint bad_name;\n#endif\nint recovered;\n",
                                      parameter);
      rejects(source, "parameter.c", source.rfind("__has_embed"), LexDiag::embed_cond_operator, 4);
    }
    constexpr std::string_view computed = R"c(#define ANGLE <__has_embed>
#if __has_embed(ANGLE)
int bad_name;
#endif
int recovered;
)c";
    rejects(computed, "computed.c", computed.rfind("ANGLE"), LexDiag::embed_cond_operator, 5);
    constexpr std::string_view malformed = R"c(#if __has_embed("outer.txt" limit(1 + __has_embed))
int bad_nested;
#endif
int recovered;
)c";
    rejects(malformed, "malformed.c", malformed.rfind("__has_embed"), LexDiag::cond_expected_lparen, 4);

    const auto [literal, literal_reports] = pp::preprocess_to_text(session, R"c(#if __has_embed(<__has_embed>) == __STDC_EMBED_FOUND__
int found;
#endif
)c", "literal.c");
    check(literal_reports.empty() && literal == "# 2 \"literal.c\"\nint found;\n", "an explicitly written resource name stays opaque");

    const auto [strict, strict_reports] = pp::preprocess_to_text(session, nested, "nested.c");
    check(strict_reports.empty() && strict == "# 2 \"nested.c\"\nint found;\n",
          "a nonempty resource can supply the limit of its own C availability probe");
    config.standard = lex::SourceStandard::cxx26;
    pp::Session cpp(host, config);
    const auto [control, reports] = pp::preprocess_to_text(cpp, nested, "nested.c");
    const auto inner = nested.rfind("__has_embed");
    check(reports.size() == 2 && reports[0].kind == LexDiag::embed_cond_operator && reports[0].primary.offset == inner &&
              reports[1].kind == LexDiag::cond_bad_token && reports[1].primary.offset == nested.find('(', inner) &&
              control == "# 4 \"nested.c\"\nint recovered;\n",
          "C++ continues to diagnose the nested operator and select its recovery branch");
  }
}

void marker_names() {
  // Put a hex digit after ESC as well as valid and invalid UTF-8 in one path.
  // The marker spelling must preserve the bytes without extending an escape.
  const std::string directory =
      "space \" slash\\n line\nreturn\r tab\t esc\x1b" "f del\x7f caf\xc3\xa9-\xff";
  const std::string shown =
      R"(space \" slash\\n line\nreturn\015 tab\t esc\033f del\177 caf)" "\xc3\xa9-" R"(\377)";
  const std::string source = "./" + directory + "/./source.cpp";
  const std::string header = "./" + directory + "/./payload.h";
  constexpr std::string_view input = "int first = __LINE__;\n#include \"payload.h\"\nint resumed = __LINE__;\n";

  for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    pp::Config config;
    config.compatibility = profile;
    pp::Session warm(host, config);
    for (unsigned line : {1u, 2u, 1u}) {
      host.files[directory + "/payload.h"] = std::string(line - 1, '\n') + "int included = __LINE__;\n";
      warm.files.new_generation();
      const auto [resident, diagnostics] = pp::preprocess_to_text(warm, input, source);
      pp::Session cold(host, config);
      const auto [fresh, cold_diagnostics] = pp::preprocess_to_text(cold, input, source);
      const auto expected = std::format(
          "# 1 \"./{0}/./source.cpp\"\nint first = 1;\n"
          "# {1} \"./{0}/./payload.h\"\nint included = {1};\n"
          "# 3 \"./{0}/./source.cpp\"\nint resumed = 3;\n", shown, line);
      check(diagnostics.empty() && cold_diagnostics.empty() && resident == expected && fresh == expected,
            "line markers keep their spelling and physical line through a header edit and restoration");
    }

    host.files[directory + "/payload.h"] = "\n#error header_marker_provenance\n";
    warm.files.new_generation();
    const auto [ignored, diagnostics] = pp::preprocess_to_text(warm,
        std::string(input) + "#error root_marker_provenance\n", source);
    const auto diagnostic_at = [&](std::string_view written, std::string_view physical, unsigned line) {
      return std::ranges::any_of(diagnostics, [&](const pp::TextDiagnostic& diagnostic) {
        return diagnostic.kind == lex::LexDiag::error_directive && diagnostic.message.file == written &&
               diagnostic.message.line == line && warm.files.path(diagnostic.primary.file) == physical;
      });
    };
    check(diagnostics.size() == 2 && diagnostic_at(header, directory + "/payload.h", 2) &&
              diagnostic_at(source, directory + "/source.cpp", 4),
          "marker escaping leaves the root and header diagnostics' names and input file identities intact");
  }
}

void presumed_pragma_markers() {
  // [cpp.line], N3096 §6.10.5, N3220 §6.10.6. The first two pragmas share
  // the next ordinary token's index. The filename changes at a constant line
  // delta, then the number changes without replacing the presumed filename.
  constexpr std::string_view input =
      "#line 40 \"first.h\"\n"
      "#pragma first\n"
      "#line 42 \"second.h\"\n"
      "#pragma second\n"
      "#line 8\n"
      "int line = __LINE__;\n"
      "#line 90 \"last.h\"\n"
      "#pragma last\n";
  constexpr std::string_view expected =
      "# 40 \"first.h\"\n#pragma first\n"
      "# 42 \"second.h\"\n#pragma second\n"
      "# 8 \"second.h\"\nint line = 8;\n"
      "# 90 \"last.h\"\n#pragma last\n";
  for (const auto standard : {lex::SourceStandard::c23, lex::SourceStandard::cxx26}) {
    MemHost host;
    pp::Config config;
    config.standard = standard;
    pp::Session session(host, config);
    const auto [output, diagnostics] = pp::preprocess_to_text(session, input, "physical.h");
    check(diagnostics.empty() && output == expected,
          "each pragma retains its own presumed marker before a shared token and at end of file");
  }
}

void escaped_line_names() {
  // [cpp.line], N3096 §6.10.5 and N3220 §6.10.6. Decode the filename once.
  // A literal backslash before t stays distinct from a tab. The digit after
  // a three-digit octal escape starts a new character.
  constexpr std::string_view input = R"src(#line 21 "tab\tand\\t.h"
const char *first = __FILE__;
#line 43 "octal\1017\011\0337.h"
const char *second = __FILE__;
)src";
  constexpr std::string_view expected = R"src(# 21 "tab\tand\\t.h"
const char *first = "tab\tand\\t.h";
# 43 "octalA7\t\0337.h"
const char *second = "octalA7\t\0337.h";
)src";
  for (auto standard : {lex::SourceStandard::c23, lex::SourceStandard::cxx26}) {
    for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      MemHost host;
      pp::Config config;
      config.standard = standard;
      config.compatibility = profile;
      pp::Session session(host, config);
      const auto [output, diagnostics] = pp::preprocess_to_text(session, input, "physical.h");
      check(diagnostics.empty() && output == expected,
            "line markers and __FILE__ quote decoded tab and octal filename escapes identically");
    }
  }
}

void file_macro_names() {
  struct PathCase {
    std::string directory;
    std::string quoted;
  };
  const std::array paths{
      PathCase{"ordinary space", "ordinary space"},
      PathCase{"quote \" slash\\n line\n7 return\r8 tab\t9 esc\x1b" "7 del\x7f" "8 "
               "caf\xc3\xa9 C1\xc2\x85" "7 LS\xe2\x80\xa8" "8 PS\xe2\x80\xa9" "9 byte\xff" "7",
               R"(quote \" slash\\n line\n7 return\0158 tab\t9 esc\0337 del\1778 caf)" "\xc3\xa9"
               R"( C1\302\2057 LS\342\200\2508 PS\342\200\2519 byte\3777)"},
  };
  constexpr std::string_view input =
      "const char *first = __FILE__;\n"
      "#include \"payload.h\"\n"
      "const char *resumed = __FILE__;\n"
      "#line 37 \"presumed \\\"quote\\\" slash\\\\name\"\n"
      "const char *renamed = __FILE__;\n";
  constexpr std::string_view header_code = "const char *included = __FILE__;\n";
  constexpr std::string_view logical = "presumed \"quote\" slash\\name";
  constexpr std::string_view logical_quoted = R"("presumed \"quote\" slash\\name")";

  for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    pp::Config config;
    config.compatibility = profile;
    pp::Session warm(host, config);
    for (const auto& item : paths) {
      const std::string source = "./" + item.directory + "/./source.cpp";
      const std::string include = "./" + item.directory + "/./payload.h";
      const std::string root_literal = "\"./" + item.quoted + "/./source.cpp\"";
      const std::string header_literal = "\"./" + item.quoted + "/./payload.h\"";
      const std::string root_path = item.directory + "/source.cpp";
      const std::string header_path = item.directory + "/payload.h";

      const auto decoded = [&](const pp::Preprocessed& result, unsigned line) {
        if (!result.diags.empty()) return false;
        const auto& region = result.region;
        struct Expected {
          std::string_view literal, value, physical;
          std::size_t offset;
        };
        const std::array expected{
            Expected{root_literal, source, root_path, input.find("__FILE__")},
            Expected{header_literal, include, header_path, header_code.find("__FILE__") + line - 1},
            Expected{root_literal, source, root_path, input.find("__FILE__", input.find("resumed"))},
            Expected{logical_quoted, logical, root_path, input.rfind("__FILE__")},
        };
        std::size_t seen = 0;
        for (std::size_t i = 0; i < region.tokens.size(); ++i) {
          const auto token = region.tokens[i];
          if (token.kind != Tk::string_lit) continue;
          if (seen == expected.size()) return false;
          const auto& want = expected[seen++];
          const auto& literal = region.literal(token);
          const auto location = region.site(i);
          if (literal.bad || literal.spelling != want.literal ||
              !std::ranges::equal(literal.units, want.value, {}, std::identity{},
                                  [](unsigned char value) { return value; }) ||
              region.files[location.file] != want.physical || location.offset != want.offset) return false;
        }
        return seen == expected.size();
      };

      for (const unsigned line : {1u, 3u, 1u}) {
        host.files[header_path] = std::string(line - 1, '\n') + std::string(header_code);
        warm.files.new_generation();
        pp::Session cold(host, config);
        const auto [resident, resident_diagnostics] = pp::preprocess_to_text(warm, input, source);
        const auto [fresh, fresh_diagnostics] = pp::preprocess_to_text(cold, input, source);
        const auto expected = std::format(
            "# 1 {0}\nconst char *first = {0};\n"
            "# {2} {1}\nconst char *included = {1};\n"
            "# 3 {0}\nconst char *resumed = {0};\n"
            "# 37 {3}\nconst char *renamed = {3};\n", root_literal, header_literal, line, logical_quoted);
        check(resident_diagnostics.empty() && fresh_diagnostics.empty() && resident == expected && fresh == expected,
              "__FILE__ and line markers quote the same source names during header edits and repair");
        check(decoded(pp::preprocess(warm, input, source), line) && decoded(pp::preprocess(cold, input, source), line),
              "__FILE__ decodes to the original bytes with the macro occurrences in their original physical files");
      }
    }
  }
}

void c23_pragma_text_encodings() {
  constexpr std::string_view path = "/c23-pragma-encoding/operand.c";
  constexpr std::array prefixes{"", "L", "u8", "u", "U"};
  // N3096 §6.10.10 and N3220 §6.10.11 remove the encoding prefix before destringization.
  const auto source = [](std::string_view prefix) {
    return std::format(R"c(  _Pragma({}"proof_marker \"folder\\\\leaf\"")
int after_pragma;
)c", prefix);
  };
  const auto malformed = [&](const auto& diagnostics, std::string_view input) {
    return diagnostics.size() == 1 && diagnostics.front().kind == lex::LexDiag::pragma_operator_malformed &&
        diagnostics.front().message.file == path && diagnostics.front().message.line == 1 &&
        diagnostics.front().primary.offset == input.find("_Pragma");
  };
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    pp::Config cpp_config;
    cpp_config.compatibility = mode;
    auto c_config = cpp_config;
    c_config.standard = lex::SourceStandard::c23;
    pp::Session cpp(host, cpp_config);
    pp::Session c(host, c_config);
    const auto [ordinary, ordinary_diagnostics] = pp::preprocess_to_text(c, source(""), path);
    check(ordinary_diagnostics.empty() && ordinary.contains(R"c(#pragma proof_marker "folder\\leaf")c") &&
              ordinary.contains("int after_pragma;"),
          "the ordinary pragma destringizes quotes and backslashes and keeps following source");
    for (const auto prefix : prefixes) {
      const auto input = source(prefix);
      pp::Session cold(host, c_config);
      const auto [resident, warm_diagnostics] = pp::preprocess_to_text(c, input, path);
      const auto [fresh, cold_diagnostics] = pp::preprocess_to_text(cold, input, path);
      check(warm_diagnostics.empty() && cold_diagnostics.empty() && resident == ordinary && fresh == ordinary,
            "all C encodings destringize identically through cold and resident text preprocessing");

      const auto [cxx_text, cxx_diagnostics] = pp::preprocess_to_text(cpp, input, path);
      const auto utf = std::string_view(prefix).starts_with('u') || std::string_view(prefix).starts_with('U');
      check(utf ? malformed(cxx_diagnostics, input) : cxx_diagnostics.empty() && cxx_text == ordinary,
            "C++ keeps its existing UTF diagnostic and ordinary and wide output");
    }

    for (const std::string_view operand : {"17", R"c(u8"one" u8"two")c", R"c(u9"proof_marker")c",
                                           R"c(R"(proof_marker)")c", R"c(u8R"(proof_marker)")c"}) {
      const auto input = std::format("  _Pragma({})\nint after_pragma;\n", operand);
      const auto [c_text, c_diagnostics] = pp::preprocess_to_text(c, input, path);
      const auto [cpp_text, cpp_diagnostics] = pp::preprocess_to_text(cpp, input, path);
      check(malformed(c_diagnostics, input) && malformed(cpp_diagnostics, input) &&
                !c_text.contains("#pragma proof_marker") && !cpp_text.contains("#pragma proof_marker"),
            "nonliteral, multiple, malformed-prefix and raw operands diagnose at the pragma operator");
    }
  }
}

void c23_pragma_text_once_edits() {
  constexpr auto header = "/c23-pragma-encoding/once.h";
  constexpr std::array roots{"/c23-pragma-encoding/first.c", "/c23-pragma-encoding/second.c"};
  constexpr auto source = "#include \"once.h\"\n#include \"once.h\"\nint after_both;\n";
  constexpr auto once = "#define RUN(literal) _Pragma(literal)\nRUN(u8\"once\")\nint in_header;\n";
  constexpr auto neutral = "#define RUN(literal) _Pragma(literal)\nRUN(u8\"proof_marker\")\nint in_header;\n";
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    pp::Config cpp;
    cpp.compatibility = mode;
    auto c = cpp;
    c.standard = lex::SourceStandard::c23;
    pp::Session warm(host, c);
    std::array<std::string, roots.size()> original;
    for (const auto [step, definition] : std::array{
             std::pair{0, once}, std::pair{1, neutral}, std::pair{2, once}}) {
      host.files[header] = definition;
      warm.files.new_generation();
      for (std::size_t i = 0; i < roots.size(); ++i) {
        pp::Session cold(host, c);
        const auto [resident, warm_diagnostics] = pp::preprocess_to_text(warm, source, roots[i]);
        const auto [fresh, cold_diagnostics] = pp::preprocess_to_text(cold, source, roots[i]);
        const auto declarations = std::ranges::count_if(resident | std::views::split('\n'), [](auto line) {
          return std::ranges::equal(line, std::string_view("int in_header;"));
        });
        check(warm_diagnostics.empty() && cold_diagnostics.empty() && resident == fresh &&
                  resident.contains("int after_both;") && declarations == (step == 1 ? 2 : 1) &&
                  resident.contains("#pragma proof_marker") == (step == 1),
              "an expanded UTF pragma applies once per C source and tracks fixed-path header edits");
        if (step == 0) original[i] = resident;
        if (step == 2) check(resident == original[i], "restoring the UTF once pragma restores the exact C output");
      }
    }
    pp::Session cxx(host, cpp);
    const auto [ignored, diagnostics] = pp::preprocess_to_text(cxx, source, roots.front());
    check(!diagnostics.empty() && std::ranges::all_of(diagnostics, [&](const auto& diagnostic) {
            return diagnostic.kind == lex::LexDiag::pragma_operator_malformed && diagnostic.message.file == header;
          }), "the same expanded header still diagnoses in C++");
    const auto [restored, restored_diagnostics] = pp::preprocess_to_text(warm, source, roots.front());
    check(restored_diagnostics.empty() && restored == original.front(),
          "preprocessing the same header in C++ leaves the resident C result intact");
  }
}

void spacing() {
  using pp::detail::separate;
  check(separate("", "-", "-") && separate("", "<", ":") && separate("", "/", "*") && separate("", "x", "y"), "pastes");
  check(!separate("", "x", "-") && !separate("", "*", "/") && !separate("", ".", ".") && !separate("", "x", "\"s\""), "no paste");
  check(separate("", "1", "+") && separate(".", ".", ".") && !separate("", "1", "'2'"), "Clang's extra rules");
}

// `pp` on a pool (#137): units of one configuration, preprocessed by several workers at once
// through one process session, equal the same units preprocessed one at a time.
using u32 = std::uint32_t;
struct AllPp {
  using Key = u32;  // how many units
  using Value = std::vector<Fp128>;
  static engine::query_task<Value> run(engine::Ctx& cx, u32 n) {
    std::vector<pp::FileId> files;
    for (u32 i = 0; i < n; ++i) files.push_back(pp::FileId{i});
    const auto& regions = co_await cx.par_map<pp::Pp>(files);
    Value out;
    for (const auto& r : regions) out.push_back(fingerprint(r.get()));
    co_return out;
  }
};

void pool() {
  namespace fs = std::filesystem;
  fs::path dir = fs::temp_directory_path() / std::format("ycxx-pp-pool-{}", std::random_device{}());
  fs::create_directories(dir);
  auto write = [&](std::string_view name, std::string_view text) { std::ofstream(dir / name) << text; };
  write("shared.h", "#pragma once\n#define TWICE(x) ((x) + (x))\n#define SHARED TWICE(21)\nint shared_fn(int);\n");
  for (int k = 0; k < 3; ++k) write(std::format("own{}.h", k), std::format("#include \"shared.h\"\n#define OWN{} {}\n", k, k));
  constexpr u32 n = 48;
  auto preprocess_all = [&](engine::Db& db) {
    db.set_provider<pp::FileContent>(pp::read_disk);
    for (u32 i = 0; i < n; ++i) {
      db.set<pp::SourceOf>(pp::FileId{i}, {std::format("u{}.cpp", i), dir.native(), {}});
      db.set<pp::FileText>(pp::FileId{i}, std::format("#include \"own{0}.h\"\n#include \"shared.h\"\nint f{1}() {{ return SHARED + OWN{0} + {1}; }}\n", i % 3, i));
    }
    return db.get<AllPp>(n);
  };
  engine::Db sequential;
  const std::vector<Fp128> want = preprocess_all(sequential);
  for (int round = 0; round < 3; ++round) {
    engine::Pool workers(8);
    engine::Db parallel(workers);
    check(preprocess_all(parallel) == want, "pp on 8 workers equals pp on one");
  }
  fs::remove_all(dir);
}

std::string text_without_markers(std::string_view output) {
  std::string body;
  while (!output.empty()) {
    const auto newline = output.find('\n');
    const auto line = output.substr(0, newline);
    if (!line.empty() && !line.starts_with("# ")) {
      body += line;
      body += '\n';
    }
    if (newline == std::string_view::npos) break;
    output.remove_prefix(newline + 1);
  }
  return body;
}

void embed_directories(lex::SourceStandard standard) {
  MemHost host;
  constexpr auto main = "/job/source/main.cpp";
  host.files[main] = R"cpp(
#include <normal.h>
#if __has_include(<resource-only.h>)
#error a resource directory must not participate in header lookup
#endif
#embed "local.bin"
#embed "choice.bin"
#if __has_embed(<data.bin>) == __STDC_EMBED_FOUND__
#embed <data.bin>
#elif __has_embed(<data.bin>) == __STDC_EMBED_EMPTY__
empty
#else
missing
#endif
)cpp";
  host.files["/job/include/normal.h"] = "header";
  host.files["/job/include/choice.bin"] = "I";
  host.files["/job/include/data.bin"] = "J";
  host.files["/job/source/local.bin"] = "L";
  host.files["/job/source/choice.bin"] = "Q";
  host.files["/job/choice.bin"] = "C";
  host.files["/job/one/choice.bin"] = "A";
  host.files["/job/two/choice.bin"] = "B";
  host.files["/job/one/data.bin"] = "X";
  host.files["/job/two/data.bin"] = "Y";
  host.files["/job/one/resource-only.h"] = "#error this header is only in a resource directory\n";

  pp::Config base;
  base.standard = standard;
  base.nostdinc = true;
  base.angle_dirs = {"/job/include"};
  pp::Session original(host, base);
  const auto preprocess = [&](pp::Session& session) {
    return pp::preprocess_to_text(session, host.files.at(main), main);
  };
  const auto words = [](std::string_view output) {
    std::istringstream input{text_without_markers(output)};
    std::string body;
    for (std::string word; input >> word;) {
      if (!body.empty()) body += ' ';
      body += word;
    }
    return body;
  };
  const auto [legacy, legacy_reports] = preprocess(original);
  check(legacy_reports.empty() && legacy.contains("# ") && words(legacy) == "header 76 81 74",
        "without a resource option text preprocessing uses the existing search");

  constexpr std::string_view flags[] = {"--embed-dir=one", "--embed-dir=two"};
  for (std::size_t i = 0; i != std::size(flags); ++i) {
    const auto taken = pp::take_option(flags, i, base);
    check(taken && *taken, "parse each explicit embed directory");
  }
  // Remove the local quoted shadow so GCC and Clang have different next choices.
  host.files.erase("/job/source/choice.bin");
  auto ordered = pp::with_system_dirs(base, "/job");
  pp::Session warm(host, ordered);
  const auto check_state = [&](std::string_view expected) {
    warm.files.new_generation();
    const auto [resident, resident_reports] = preprocess(warm);
    pp::Session cold(host, ordered);
    const auto [fresh, fresh_reports] = preprocess(cold);
    check(resident_reports.empty() && fresh_reports.empty() && words(resident) == expected && resident == fresh,
          "explicit embed resolves bytes and availability identically in cold and resident text");
  };
  check_state("header 76 65 88");
  const auto computed = warm.stats.computed;
  host.files["/job/two/data.bin"] = "Z";
  check_state("header 76 65 88");
  check(warm.stats.computed == computed, "edits to an unselected resource reuse the resident region");
  host.files["/job/one/data.bin"] = "D";
  check_state("header 76 65 68");
  host.files["/job/one/data.bin"].clear();
  check_state("header 76 65 empty");
  host.files.erase("/job/one/data.bin");
  check_state("header 76 65 90");
  host.files.erase("/job/two/data.bin");
  check_state("header 76 65 missing");
  host.files["/job/one/data.bin"] = "X";
  host.files["/job/two/data.bin"] = "Y";
  check_state("header 76 65 88");

  auto clang = base;
  clang.compatibility = ast::Compatibility::clang;
  clang = pp::with_system_dirs(std::move(clang), "/job");
  pp::Session clang_session(host, clang);
  const auto [clang_output, clang_reports] = preprocess(clang_session);
  check(clang_reports.empty() && words(clang_output) == "header 76 67 88",
        "Clang tries cwd only for the quoted resource before its explicit directories");
  auto gcc_after_clang = clang;
  gcc_after_clang.compatibility = ast::Compatibility::gcc;
  gcc_after_clang.nostdinc = true;
  gcc_after_clang = pp::with_system_dirs(std::move(gcc_after_clang), "/job");
  pp::Session gcc_session(host, gcc_after_clang);
  const auto [gcc_output, gcc_reports] = preprocess(gcc_session);
  check(gcc_reports.empty() && gcc_after_clang.embed_quote_cwd.empty() && words(gcc_output) == "header 76 65 88",
        "reconfiguring for GCC clears Clang's request working directory");
  std::ranges::reverse(ordered.embed_dirs);
  pp::Session reversed(host, ordered);
  const auto [reversed_output, reversed_reports] = preprocess(reversed);
  check(reversed_reports.empty() && words(reversed_output) == "header 76 66 89" &&
            ordered.fingerprint() != warm.config.fingerprint(),
        "explicit resource order changes results and the key");

  if (standard == lex::SourceStandard::c23) {
    pp::Session cold(host, warm.config);
    const auto resident = run(warm, host, main);
    const auto fresh = run(cold, host, main);
    check(resident.diags.empty() && fresh.diags.empty() && resident.region == fresh.region &&
              text(resident.region) == "header 76 65 88",
          "C token production resolves embedded resources identically cold and resident");
  }

  engine::Db db;
  db.set_provider<pp::FileContent>(pp::read_disk);
  for (const auto& [path, contents] : host.files) db.set<pp::FileContent>(pp::path_id(path), contents);
  const pp::FileId file{0};
  db.set<pp::FileText>(file, host.files.at(main));
  const auto source_mode = [&](const pp::Config& config, std::string_view expected) {
    db.set<pp::SourceOf>(file, {main, "/job", config});
    const auto& region = db.get<pp::Pp>(file);
    check(text(region) == expected && db.diags_of<pp::Pp>(file).empty(),
          "one resident path follows the current ordered resource configuration");
  };
  source_mode(warm.config, "header 76 65 88");
  source_mode(ordered, "header 76 66 89");
  source_mode(clang, "header 76 67 88");
  source_mode(warm.config, "header 76 65 88");
}

void embed_directory_encoding(lex::SourceStandard standard) {
  pp::Config config;
  config.standard = standard;
  config.compatibility = ast::Compatibility::clang;
  config.nostdinc = true;
  config.embed_dirs = {"first", "", "second"};
  config.openmp = true;
  config.threadsafe_statics = false;
  config = pp::with_system_dirs(std::move(config), "/work");
  pp::Source source{"main.cpp", "/work", config};
  const auto encode = [](const pp::Source& input) {
    engine::Sink bytes;
    engine::serialize(bytes, input);
    return bytes;
  };
  const auto configured = encode(source);
  engine::Source read(configured.bytes());
  const auto restored = engine::deserialize<pp::Source>(read).config;
  check(!read.failed() && read.done() && restored.standard == standard && restored.openmp && !restored.threadsafe_statics &&
        restored.embed_dirs == std::vector<std::string>{"/work/first", "/work", "/work/second"} &&
        restored.embed_quote_cwd == "/work" && restored.fingerprint() == config.fingerprint(),
        "the source codec retains ordered directories, cwd, and the existing option bits");

  auto legacy = source;
  legacy.config.embed_dirs.clear();
  legacy.config.embed_quote_cwd.clear();
  const auto plain = encode(legacy);
  engine::Source old_read(plain.bytes());
  const auto old_source = engine::deserialize<pp::Source>(old_read);
  check(!old_read.failed() && old_read.done() && old_source.config.embed_dirs.empty() &&
        old_source.config.embed_quote_cwd.empty() &&
        old_source.config.fingerprint() != config.fingerprint(),
        "a source without explicit resource options keeps its base encoding");
  const std::array legacy_options{std::byte{0}, std::byte{0}, std::byte{0}, std::byte{0},
      standard == lex::SourceStandard::c23 ? std::byte{3} : std::byte{1},
      std::byte{0}, std::byte{0}, std::byte{0}, std::byte{0}};
  check(plain.bytes().size() >= legacy_options.size() &&
            std::ranges::equal(plain.bytes().last(legacy_options.size()), legacy_options),
        "with no explicit directories the final option word and statics byte keep their legacy byte layout");
  const auto bit = std::ranges::mismatch(plain.bytes(), configured.bytes());
  if (configured.bytes().size() > plain.bytes().size() && bit.in1 != plain.bytes().end()) {
    const auto flag_offset = static_cast<std::size_t>(bit.in1 - plain.bytes().begin());
    auto prefix = std::ranges::to<std::vector>(configured.bytes().first(plain.bytes().size()));
    prefix[flag_offset] ^= std::byte{0x80};
    check(flag_offset == plain.bytes().size() - 2 && std::ranges::equal(prefix, plain.bytes()),
          "the explicit resource tail changes only bit 63 of the preceding legacy record");
    engine::Sink tail;
    engine::serialize(tail, config.embed_dirs);
    engine::serialize(tail, config.embed_quote_cwd);
    check(std::ranges::equal(configured.bytes().subspan(plain.bytes().size()), tail.bytes()),
          "the optional tail retains its directory order and quoted cwd");
    auto invalid = std::vector<std::byte>(configured.bytes().begin(), configured.bytes().end());
    invalid[flag_offset] |= std::byte{0x40};
    engine::Source reserved(invalid);
    (void)engine::deserialize<pp::Source>(reserved);
    check(reserved.failed(), "another high bit remains invalid");
  } else {
    check(false, "the explicit option must set a wire bit before the tail");
  }
  engine::Source truncated(configured.bytes().first(configured.bytes().size() - 1));
  (void)engine::deserialize<pp::Source>(truncated);
  check(truncated.failed(), "a truncated resource search tail is rejected");
  auto wrong_cwd = source;
  wrong_cwd.config.compatibility = ast::Compatibility::gcc;
  const auto invalid_cwd = encode(wrong_cwd);
  engine::Source gcc_read(invalid_cwd.bytes());
  (void)engine::deserialize<pp::Source>(gcc_read);
  check(gcc_read.failed(), "a GCC resource configuration cannot carry Clang's cwd");

  auto first = config;
  auto second = config;
  first.embed_dirs = {std::string("a\0b", 3), "c"};
  second.embed_dirs = {"a", std::string("b\0c", 3)};
  check(first.fingerprint() != second.fingerprint(), "the key retains directory boundaries even for framed inputs");
}

bool text_error_at(const std::vector<pp::TextDiagnostic>& diagnostics, pp::FileId file, std::size_t offset) {
  return diagnostics.size() == 1 && diagnostics.front().message.error && diagnostics.front().primary.file == file &&
         diagnostics.front().primary.offset == offset;
}

void balanced_conditional_probe_operands() {
  using lex::LexDiag;
  struct Rejection {
    std::string_view condition, anchor;
    LexDiag diagnostic;
    bool c_only = false;
    bool closed = true;
  };
  constexpr std::array rejected{
      Rejection{"__has_c_attribute(scope(inner))", "(inner", LexDiag::cond_bad_token, true},
      Rejection{"__has_builtin((__builtin_memcmp))", "(__builtin", LexDiag::cond_expected_rparen},
      Rejection{"__has_include((\"absent.h\"))", "(\"", LexDiag::include_expected},
      Rejection{"__has_include((\"absent.h\")", "__has_include", LexDiag::cond_expected_rparen, false, false},
  };
  constexpr std::string_view path = "conditional-probe.src";
  MemHost host;
  host.files["virtual/nested)name.h"] = "";
  for (const auto standard : {lex::SourceStandard::c23, lex::SourceStandard::cxx26}) {
    for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = standard;
      config.compatibility = profile;
      config.angle_dirs = {"virtual"};
      pp::Session session(host, config);
      const auto [included, reports] = pp::preprocess_to_text(session,
          "#if __has_include(<nested)name.h>)\nint present;\n#endif\n", path);
      check(reports.empty() && text_without_markers(included) == "int present;\n",
            "a closing parenthesis inside a header-name token leaves the probe open");
      for (const auto& test : rejected) {
        if (test.c_only && standard != lex::SourceStandard::c23) continue;
        std::string input = "#define KEEP 1\n#if ";
        input += test.condition;
        if (test.closed) input += " || defined(KEEP)";
        input += "\nint same_directive;\n#endif\n#if defined(KEEP)\nint next_directive;\n#endif\n";
        const auto [output, diagnostics] = pp::preprocess_to_text(session, input, path);
        check(text_error_at(diagnostics, session.files.id(path), input.find(test.anchor)) &&
                  diagnostics.front().kind == test.diagnostic, test.condition);
        check(text_without_markers(output) == (test.closed ? "int same_directive;\nint next_directive;\n"
                                                          : "int next_directive;\n"),
              "probe recovery reaches the following conditional tokens and the next directive");
      }
    }
  }
}

void has_builtin_source_standard() {
  constexpr std::string_view input = R"(
#if __has_builtin(__atomic_load_n)
int atomic_probe = 1;
#else
int atomic_probe = 0;
#endif
#define PROBE(name) __has_builtin(name)
int memory_probe = PROBE(__builtin_memcmp);
int offset_probe = __has_builtin(__builtin_offsetof);
int unknown_probe = __has_builtin(__ycxx_missing);
)";
  constexpr std::string_view path = "builtin-probe.src";
  constexpr std::string_view cpp_body =
      "int atomic_probe = 1;\nint memory_probe = 1;\nint offset_probe = 1;\nint unknown_probe = 0;\n";
  constexpr std::string_view c_body =
      "int atomic_probe = 0;\nint memory_probe = 0;\nint offset_probe = 0;\nint unknown_probe = 0;\n";
  for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    pp::Config cpp;
    cpp.target = &ast::x86_64_linux;
    cpp.compatibility = profile;
    auto c = cpp;
    c.standard = lex::SourceStandard::c23;
    pp::Session cold_cpp(host, cpp);
    pp::Session cold_c(host, c);
    const auto [cpp_output, cpp_diagnostics] = pp::preprocess_to_text(cold_cpp, input, path);
    const auto [c_output, c_diagnostics] = pp::preprocess_to_text(cold_c, input, path);
    check(cpp_diagnostics.empty() && text_without_markers(cpp_output) == cpp_body,
          "C++ preserves its builtin probe answers");
    check(c_diagnostics.empty() && text_without_markers(c_output) == c_body,
          "C does not advertise unsupported builtins");

    for (const auto* config : {&cpp, &c, &cpp}) {
      const auto [output, diagnostics] = pp::preprocess_to_text(pp::session_for(*config), input, path);
      check(output == (config == &c ? c_output : cpp_output) && diagnostics.empty(),
            "resident text builtin probes match cold text after each language change");
    }
  }
}

void c23_attribute_operand() {
  constexpr std::string_view valid = R"(
#define ATTRIBUTE project_vendor :: unused_attribute
#ifndef __has_c_attribute
#error missing C attribute operator
#endif
#if !defined(__has_c_attribute)
#error missing defined operator result
#endif
#if __has_c_attribute(unknown_attribute) || __has_c_attribute(ATTRIBUTE)
#error unknown attribute advertised
#endif
#if __has_c_attribute(defined)
#error unknown identifier advertised
#endif
int marker;
)";
  constexpr std::string_view bad_macro = "#define ATTRIBUTE 17\n#if __has_c_attribute(ATTRIBUTE)\n#endif\n";
  constexpr std::string_view macro_close = R"(
#define CLOSE some_attribute )
#define FLAG 1
#if __has_c_attribute(CLOSE || !defined(FLAG)
#error incorrect expansion across the closing parenthesis
#endif
int marker;
)";
  constexpr std::string_view macro_open = "#define OPEN (\n#if __has_c_attribute OPEN unknown)\n#endif\nint marker;\n";
  constexpr std::string_view path = "c23-attribute.c";
  for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = profile;
    pp::Session session(host, config);
    const auto [accepted, accepted_diagnostics] = pp::preprocess_to_text(session, valid, path);
    check(accepted_diagnostics.empty() && text_without_markers(accepted) == "int marker;\n",
          "C attribute probes recognize the operator and report unknown valid attribute names as unavailable");
    for (const auto& [input, anchor] : std::array{
           std::pair<std::string_view, std::string_view>{"#if __has_c_attribute(17)\n#endif\n", "17"},
           std::pair<std::string_view, std::string_view>{"#if __has_c_attribute(vendor::)\n#endif\n", ")"},
           std::pair<std::string_view, std::string_view>{"#if __has_c_attribute(vendor name)\n#endif\n", "name"},
           std::pair<std::string_view, std::string_view>{"#if __has_c_attribute(__has_include)\n#endif\n", "__has_include"},
           std::pair<std::string_view, std::string_view>{"#if __has_c_attribute(scope::__has_embed)\n#endif\n", "__has_embed"},
           std::pair<std::string_view, std::string_view>{"#if __has_c_attribute(__has_c_attribute::name)\n#endif\n", "__has_c_attribute"}}) {
      const auto [rejected, diagnostics] = pp::preprocess_to_text(session, input, path);
      check(text_error_at(diagnostics, session.files.id(path), input.rfind(anchor)),
            "C attribute probes reject a malformed attribute token at the first bad token");
    }
    const auto [expanded, expanded_diagnostics] = pp::preprocess_to_text(session, bad_macro, path);
    check(expanded_diagnostics.size() == 1, "C attribute probes validate the macro replacement of the operand");
    const auto [closed, closed_diagnostics] = pp::preprocess_to_text(session, macro_close, path);
    check(closed_diagnostics.empty() && text_without_markers(closed) == "int marker;\n",
          "C attribute probes accept a macro-supplied closing parenthesis");
    const auto [opened, opened_diagnostics] = pp::preprocess_to_text(session, macro_open, path);
    if (profile == ast::Compatibility::clang) {
      check(!opened_diagnostics.empty() && opened_diagnostics.front().primary.file == session.files.id(path) &&
                opened_diagnostics.front().primary.offset == macro_open.rfind("OPEN"),
            "Clang compatibility requires the initial attribute-probe parenthesis to be present before expansion");
    } else {
      check(opened_diagnostics.empty() && text_without_markers(opened) == "int marker;\n",
            "spec and GCC recognize an initial macro-supplied attribute-probe parenthesis");
    }

    pp::Session resident(host, config);
    const auto [initial, initial_diagnostics] = pp::preprocess_to_text(resident, valid, path);
    check(initial == accepted && initial_diagnostics.empty(), "the resident C attribute probe matches its cold result");
    const auto [invalid, invalid_diagnostics] = pp::preprocess_to_text(resident, bad_macro, path);
    check(invalid == expanded && expanded_diagnostics.size() == 1 &&
              text_error_at(invalid_diagnostics, resident.files.id(path), expanded_diagnostics.front().primary.offset) &&
              invalid_diagnostics.front().kind == expanded_diagnostics.front().kind,
          "editing the operand macro to a number invalidates the resident probe at the cold diagnostic site");
    const auto [restored, restored_diagnostics] = pp::preprocess_to_text(resident, valid, path);
    check(restored == accepted && restored_diagnostics.empty(),
          "restoring the operand macro restores the cold C attribute probe result");
    const auto [closed_again, closed_again_diagnostics] = pp::preprocess_to_text(resident, macro_close, path);
    check(closed_again == closed && closed_again_diagnostics.empty(),
          "the resident C attribute probe accepts the same replacement close as the cold preprocessor");
    const auto [opened_again, opened_again_diagnostics] = pp::preprocess_to_text(resident, macro_open, path);
    check(opened_again == opened && opened_again_diagnostics.size() == opened_diagnostics.size() &&
              (opened_diagnostics.empty() || opened_again_diagnostics.front().primary.offset ==
                                                  opened_diagnostics.front().primary.offset),
          "the resident C attribute probe enforces the selected opening-parenthesis rule");
  }
}

void c23_attribute_macro_argument() {
  constexpr std::string_view valid = R"fixture(// PP-EXPECT: int protected_direct_defined;
// PP-EXPECT: int direct_attribute_operand;
// PP-EXPECT: int wrapped_attribute_operand;
// PP-EXPECT: int scoped_attribute_prefix;
// PP-EXPECT: int scoped_attribute_identifier;
// PP-EXPECT: int trimmed_attribute_operand;
#define INSPECT_ATTRIBUTE(operand) __has_c_attribute(operand)
#define REMOVE_TRAILING_TOKENS()
#define ACTIVE_ALIAS absent_name_3577

#if defined ACTIVE_ALIAS && defined(ACTIVE_ALIAS) && !defined(absent_name_3577)
int protected_direct_defined;
#else
#error an ordinary defined operand expanded
#endif

#if __has_c_attribute(defined) == 0
int direct_attribute_operand;
#else
#error invented direct attribute reported supported
#endif

#if INSPECT_ATTRIBUTE(defined) == 0
int wrapped_attribute_operand;
#else
#error invented wrapped attribute reported supported
#endif

#if INSPECT_ATTRIBUTE(defined::survey_slot_3577) == 0
int scoped_attribute_prefix;
#else
#error invented attribute prefix reported supported
#endif

#if INSPECT_ATTRIBUTE(survey_scope_3577::defined) == 0
int scoped_attribute_identifier;
#else
#error invented scoped attribute reported supported
#endif

#if INSPECT_ATTRIBUTE(defined REMOVE_TRAILING_TOKENS()) == 0
int trimmed_attribute_operand;
#else
#error invented trimmed attribute reported supported
#endif
)fixture";
  constexpr std::string_view malformed = R"fixture(#define INSPECT_ATTRIBUTE(operand) __has_c_attribute(operand)
#if INSPECT_ATTRIBUTE(defined 73)
int accepted_malformed_operand;
#endif
)fixture";
  constexpr std::string_view adjacent = R"fixture(// PP-EXPECT: int direct_defined_resumed;
// PP-EXPECT: int negated_absence_resumed;
#define PROBE_ATTRIBUTE(tokens) __has_c_attribute(tokens)
#define THROUGH_ATTRIBUTE_WRAPPER(tokens) PROBE_ATTRIBUTE(tokens)
#define ACTIVE_ALIAS missing_direct_operand_3577

#if THROUGH_ATTRIBUTE_WRAPPER(defined) || defined(ACTIVE_ALIAS)
int direct_defined_resumed;
#else
#error defined failed after nested attribute probe
#endif

#if THROUGH_ATTRIBUTE_WRAPPER(defined::invented_token_3577) == 0 && !defined(missing_direct_operand_3577)
int negated_absence_resumed;
#else
#error negated defined failed after nested attribute probe
#endif
)fixture";
  constexpr std::string_view expected =
      "int protected_direct_defined;\nint direct_attribute_operand;\nint wrapped_attribute_operand;\n"
      "int scoped_attribute_prefix;\nint scoped_attribute_identifier;\nint trimmed_attribute_operand;\n";
  for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = profile;
    constexpr std::string_view path = "c23-attribute-macro-argument.c";
    pp::Session session(host, config);
    const auto [accepted, accepted_diagnostics] = pp::preprocess_to_text(session, valid, path);
    check(accepted_diagnostics.empty() && text_without_markers(accepted) == expected,
          "C macro arguments preserve defined as an attribute name and direct defined protects its operand");
    const auto [boundary, boundary_diagnostics] = pp::preprocess_to_text(session, adjacent, path);
    check(boundary_diagnostics.empty() &&
              text_without_markers(boundary) == "int direct_defined_resumed;\nint negated_absence_resumed;\n",
          "ordinary defined resumes after a nested C attribute probe");
    const auto [rejected, rejected_diagnostics] = pp::preprocess_to_text(session, malformed, path);
    check(text_error_at(rejected_diagnostics, session.files.id(path), malformed.find("73")) &&
              rejected_diagnostics.front().kind == lex::LexDiag::cond_bad_token &&
              rejected_diagnostics.front().message.file == path && rejected_diagnostics.front().message.line == 2 &&
              rejected_diagnostics.front().message.column == 31,
          "a malformed wrapped C attribute points at the written non-identifier");

    pp::Session resident(host, config);
    const auto [initial, initial_diagnostics] = pp::preprocess_to_text(resident, valid, path);
    check(initial == accepted && initial_diagnostics.empty(),
          "resident C preprocessing accepts defined as a wrapped attribute name");
    const auto [invalid, invalid_diagnostics] = pp::preprocess_to_text(resident, malformed, path);
    check(invalid == rejected && text_error_at(invalid_diagnostics, resident.files.id(path), malformed.find("73")) &&
              invalid_diagnostics.front().kind == lex::LexDiag::cond_bad_token &&
              invalid_diagnostics.front().message.file == path && invalid_diagnostics.front().message.line == 2 &&
              invalid_diagnostics.front().message.column == 31,
          "a resident edit reports the malformed wrapped C attribute at the written token");
    const auto [restored, restored_diagnostics] = pp::preprocess_to_text(resident, valid, path);
    check(restored == accepted && restored_diagnostics.empty(),
          "repairing a wrapped C attribute restores the resident result");
  }
}

void has_builtin_expressions() {
  // Target-specific and general answers agree between `#if` and ordinary expressions.
  for (const ast::Target* target : {&ast::aarch64_darwin, &ast::x86_64_linux, &ast::aarch64_linux,
                                    &ast::wasm32_unknown, &ast::wasm32_wasip1, &ast::wasm64_unknown, &ast::wasm64_wasip1}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      MemHost host;
      pp::Config cfg;
      cfg.target = target;
      cfg.compatibility = mode;
      pp::Session s(host, cfg);
      const bool srcloc_target = target->supports(ast::NativeOperation::source_location_descriptor);
      auto p = pp::preprocess(s, R"cpp(
#if !__has_builtin(__builtin_memcmp) || __has_builtin(__ycxx_missing) || __has_builtin(__is_constructible)
#error unexpected directive answer
#endif
int memcmp_ok = __has_builtin(__builtin_memcmp);
int missing_ok = __has_builtin(__ycxx_missing);
int partial_ok = __has_builtin(__is_constructible);
int offset_ok = __has_builtin(__builtin_offsetof);
int srcloc_ok = __has_builtin(__builtin_source_location);
int atomic_ok = __has_builtin(__atomic_load_n);
)cpp", "probe.cpp");
      check(p.diags.empty(), "ordinary and directive __has_builtin probes preprocess cleanly");
      std::string want = std::format(
          "int memcmp_ok = 1 ; int missing_ok = 0 ; int partial_ok = 0 ; int offset_ok = 1 ; "
          "int srcloc_ok = {} ; int atomic_ok = {} ;",
          srcloc_target ? 1 : 0, 1);
      check(text(p.region) == want, "ordinary __has_builtin matches target and advertisement answers");
    }
  }

  // Provenance: direct builtin expansion and nested expansion through an includer's macro binding.
  {
    MemHost host;
    host.files["use.h"] = "int b = WRAP(__builtin_memcmp);\n";
    std::string main_src = "#define WRAP(x) __has_builtin(x)\nint a = __has_builtin(__builtin_memcmp);\n#include \"use.h\"\n";
    host.files["main.cpp"] = main_src;
    pp::Session s(host);
    auto p = run(s, host);
    const pp::Region& r = p.region;
    check(p.diags.empty() && text(r) == "int a = 1 ; int b = 1 ;", "direct and macro-wrapped __has_builtin");
    // Token 3 is `1` in `int a = 1 ;`; token 8 is `1` in `int b = 1 ;`.
    const u32 direct_pos = static_cast<u32>(main_src.find("__has_builtin(__builtin_memcmp)"));
    const u32 body_pos = static_cast<u32>(main_src.find("__has_builtin(x)"));
    const u32 wrap_site = static_cast<u32>(host.files["use.h"].find("WRAP"));
    const pp::TokLoc direct_loc = r.locs.at(3);
    check(direct_loc.file == 0 && direct_loc.offset == direct_pos && direct_loc.expansion != 0,
          "direct __has_builtin keeps its spelling offset and expansion");
    const pp::Expansion& direct_exp = r.expansions.at(direct_loc.expansion);
    check(direct_exp.kind == pp::ExpansionKind::builtin &&
              r.names.at(direct_exp.macro) == "__has_builtin" &&
              direct_exp.parent == 0 &&
              direct_exp.site_file == 0 && direct_exp.site_offset == direct_pos,
          "direct __has_builtin records a builtin expansion");

    const pp::TokLoc wrapped_loc = r.locs.at(8);
    const pp::Expansion& wrapped_exp = r.expansions.at(wrapped_loc.expansion);
    check(wrapped_exp.kind == pp::ExpansionKind::builtin &&
              r.names.at(wrapped_exp.macro) == "__has_builtin" &&
              wrapped_exp.parent != 0 &&
              wrapped_exp.site_file == 0 && wrapped_exp.site_offset == body_pos &&
              r.expansions.at(wrapped_exp.parent).kind == pp::ExpansionKind::function &&
              r.names.at(r.expansions.at(wrapped_exp.parent).macro) == "WRAP" &&
              r.site(8) == pp::TokLoc{1, 0, wrap_site},
          "macro-wrapped __has_builtin chains its builtin expansion under the outer macro");

    auto [printed, msgs] = pp::preprocess_to_text(s, "int a = __has_builtin(\n  __builtin_memcmp\n) + 5;\n", "line.cpp");
    check(msgs.empty() && printed == "# 1 \"line.cpp\"\nint a = 1 + 5;\n",
          "multi-line __has_builtin continues its output line in -E");

    auto [with_pragma, pragma_msgs] =
        pp::preprocess_to_text(s, "int a = __has_builtin(\n#pragma probe\n  __builtin_memcmp);\n", "pragma.cpp");
    check(pragma_msgs.empty() && with_pragma.contains("#pragma probe\n") && with_pragma.contains("1\n"),
          "direct multi-line __has_builtin allows passthrough #pragma");
  }

  // `#undef __has_builtin` and `#define __has_builtin` participate in macro lookup and cached header traces.
  {
    MemHost host;
    host.files["probe.h"] =
        "#ifdef __has_builtin\n"
        "#if defined(__has_builtin)\n"
        "int def = __has_builtin(__builtin_memcmp);\n"
        "#endif\n"
        "#else\n"
        "int __has_builtin = 9;\n"
        "#endif\n";
    host.files["default.cpp"] = "#include \"probe.h\"\n";
    host.files["undef.cpp"] = "#undef __has_builtin\n#include \"probe.h\"\n";
    host.files["custom.cpp"] = "#undef __has_builtin\n#define __has_builtin(x) 42\n#include \"probe.h\"\n";
    pp::Session warm(host);
    auto d = run(warm, host, "default.cpp");
    auto u = run(warm, host, "undef.cpp");
    auto c = run(warm, host, "custom.cpp");
    pp::Session cold_u(host), cold_c(host);
    check(d.diags.empty() && text(d.region) == "int def = 1 ;", "default __has_builtin in header");
    check(u.diags.empty() && text(u.region) == "int __has_builtin = 9 ;" && u.region == run(cold_u, host, "undef.cpp").region,
          "#undef __has_builtin invalidates cached header and leaves identifier ordinary");
    check(c.diags.empty() && text(c.region) == "int def = 42 ;" && c.region == run(cold_c, host, "custom.cpp").region,
          "redefining __has_builtin after #undef overrides both #if and expression probes");

    auto direct_redef = pp::preprocess(warm, "#define __has_builtin(x) 42\nint v = __has_builtin(foo);\n", "redef.cpp");
    check(kinds(direct_redef) == std::vector{lex::LexDiag::macro_redefined} && text(direct_redef.region) == "int v = 42 ;",
          "redefining __has_builtin without #undef reports macro_redefined and applies replacement");
  }

  // Compatibility modes and cached header traces when a macro shadows or names the operand.
  for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    MemHost host;
    host.files["h.h"] =
        "int alias = __has_builtin(ALIAS);\n"
        "int shadowed = __has_builtin(__builtin_strlen);\n"
        "#if __has_builtin(ALIAS)\nint dir_alias = 1;\n#else\nint dir_alias = 0;\n#endif\n"
        "#if __has_builtin(__builtin_strlen)\nint dir_shadowed = 1;\n#else\nint dir_shadowed = 0;\n#endif\n";
    host.files["plain.cpp"] = "#include \"h.h\"\n";
    host.files["macros.cpp"] = "#define ALIAS __builtin_memcmp\n#define __builtin_strlen custom_len\n#include \"h.h\"\n";
    pp::Config cfg;
    cfg.compatibility = mode;
    pp::Session warm(host, cfg);
    auto first = run(warm, host, "plain.cpp");
    auto second = run(warm, host, "macros.cpp");
    pp::Session cold(host, cfg);
    auto fresh = run(cold, host, "macros.cpp");
    check(first.diags.empty() && second.diags.empty(), "mode macro-operand probe has no diagnostics");
    check(second.region == fresh.region && second.diags == fresh.diags, "warm header trace matches cold session");
    if (mode == ast::Compatibility::gcc) {
      check(text(second.region) == "int alias = 1 ; int shadowed = 0 ; int dir_alias = 1 ; int dir_shadowed = 0 ;",
            "GCC mode macro-expands __has_builtin operands in directives and expressions");
    } else {
      check(text(second.region) == "int alias = 0 ; int shadowed = 1 ; int dir_alias = 0 ; int dir_shadowed = 1 ;",
            "spec and Clang modes inspect the unexpanded __has_builtin identifier");
    }

    auto self = pp::preprocess(cold, "#define M __has_builtin(M\nint x = M);\n", "self.cpp");
    check(self.diags.empty() && text(self.region) == "int x = 0 ;",
          "active macro read into __has_builtin operand stays painted");
    auto mutual = pp::preprocess(cold, "#define N M\n#define M __has_builtin(N\nint x = M);\n", "mutual.cpp");
    check(mutual.diags.empty() && text(mutual.region) == "int x = 0 ;",
          "mutual macro cycle across split-paren __has_builtin stays painted");

    auto delims = pp::preprocess(
        cold,
        "#define LP (\n#define RP )\n#define EMPTY\n#define ARG __builtin_memcmp\n"
        "int a = __has_builtin LP ARG RP;\nint b = __has_builtin EMPTY (__builtin_memcmp);\n",
        "delims.cpp");
    if (mode == ast::Compatibility::gcc) {
      check(delims.diags.empty() && text(delims.region) == "int a = 1 ; int b = 1 ;",
            "GCC mode macro-expands parentheses and empty macros before __has_builtin");
      auto nested_open = pp::preprocess(cold, "#define M __has_builtin(\nint x = __has_builtin(M __builtin_memcmp));\n", "nested.cpp");
      check(kinds(nested_open) == std::vector{lex::LexDiag::cond_expected_rparen} && text(nested_open.region) == "int x = 0 ;",
            "GCC mode evaluates nested macro-supplied __has_builtin( cleanly");
    } else {
      check(kinds(delims) == std::vector{lex::LexDiag::cond_expected_lparen, lex::LexDiag::cond_expected_lparen},
            "spec and Clang modes require an unexpanded '(' immediately after __has_builtin");
    }
  }

  // Malformed operands preserve physical byte offsets across UTF-8, splices and macro arguments.
  {
    MemHost host;
    pp::Session s(host);
    std::string src =
        "/* αβγ */ int a = __has_builtin();\n"
        "int b = \\\n__has_builtin(123, 456);\n"
        "int c = __has_builtin(__builtin_memcmp, 1);\n"
        "#define M(x) __has_builtin(x)\n"
        "int d = M(99);\n"
        "int e = __has_builtin 0;\n"
        "int f = __has_builtin(__builtin_memcmp";
    auto p = pp::preprocess(s, src, "bad.cpp");
    check(kinds(p) == std::vector{lex::LexDiag::cond_expected_rparen, lex::LexDiag::cond_expected_rparen,
                                  lex::LexDiag::cond_expected_rparen, lex::LexDiag::cond_expected_rparen,
                                  lex::LexDiag::cond_expected_lparen, lex::LexDiag::cond_expected_rparen},
          "malformed __has_builtin diagnostics");
    std::vector<u32> offsets;
    for (const pp::Diag& d : p.diags) offsets.push_back(d.offset);
    const std::vector<u32> want_offsets{
        static_cast<u32>(src.find(");")),
        static_cast<u32>(src.find("123")),
        static_cast<u32>(src.find(", 1)")),
        static_cast<u32>(src.find("99")),
        static_cast<u32>(src.find("0;")),
        static_cast<u32>(src.rfind("__has_builtin")),
    };
    check(offsets == want_offsets, "malformed __has_builtin diagnostics preserve exact byte offsets");
  }
}

void target_versioning_and_environments() {
  // Valid target version & environment parsing and canonical round-tripping (#3676).
  {
    auto gnu228 = ast::parse_target("x86_64-linux-gnu.2.28");
    check(gnu228.has_value() && gnu228->target == &ast::x86_64_linux &&
              gnu228->environment == ast::TargetEnvironment::gnu &&
              gnu228->version == ast::TargetVersion{2, 28, 0} &&
              ast::format_target_spec(*gnu228) == "x86_64-pc-linux-gnu.2.28",
          "parse x86_64-linux-gnu.2.28");

    auto gnu_patch = ast::parse_target("aarch64-linux-gnu.2.34.1");
    check(gnu_patch.has_value() && gnu_patch->target == &ast::aarch64_linux &&
              gnu_patch->environment == ast::TargetEnvironment::gnu &&
              gnu_patch->version == ast::TargetVersion{2, 34, 1} &&
              ast::format_target_spec(*gnu_patch) == "aarch64-unknown-linux-gnu.2.34.1",
          "parse aarch64-linux-gnu.2.34.1");

    auto x64_ycxx = ast::parse_target("x86_64-linux-ycxx");
    check(x64_ycxx.has_value() && x64_ycxx->target == &ast::x86_64_linux &&
              x64_ycxx->environment == ast::TargetEnvironment::ycxx && x64_ycxx->version.empty() &&
              ast::format_target_spec(*x64_ycxx) == "x86_64-unknown-linux-ycxx",
          "parse x86_64-linux-ycxx");

    auto a64_ycxx = ast::parse_target("aarch64-unknown-linux-ycxx");
    check(a64_ycxx.has_value() && a64_ycxx->target == &ast::aarch64_linux &&
              a64_ycxx->environment == ast::TargetEnvironment::ycxx && a64_ycxx->version.empty() &&
              ast::format_target_spec(*a64_ycxx) == "aarch64-unknown-linux-ycxx",
          "parse aarch64-unknown-linux-ycxx");

    auto mac14 = ast::parse_target("arm64-apple-macos14.2");
    check(mac14.has_value() && mac14->target == &ast::aarch64_darwin &&
              mac14->environment == ast::TargetEnvironment::darwin &&
              mac14->version == ast::TargetVersion{14, 2, 0} &&
              mac14->version.darwin_min_required_macro() == 140200u &&
              ast::format_target_spec(*mac14) == "arm64-apple-macos14.2",
          "parse arm64-apple-macos14.2");

    auto macosx12 = ast::parse_target("arm64-apple-macosx12.0");
    check(macosx12.has_value() && macosx12->target == &ast::aarch64_darwin &&
              macosx12->version == ast::TargetVersion{12, 0, 0} &&
              ast::format_target_spec(*macosx12) == "arm64-apple-macos12.0",
          "parse arm64-apple-macosx12.0");

    auto darwin23 = ast::parse_target("arm64-apple-darwin23");
    check(darwin23.has_value() && darwin23->target == &ast::aarch64_darwin &&
              darwin23->version == ast::TargetVersion{14, 0, 0} &&
              ast::format_target_spec(*darwin23) == "arm64-apple-macos14.0",
          "parse arm64-apple-darwin23 as macOS 14.0");
  }

  // Malformed or unsupported target version suffixes fail cleanly.
  for (std::string_view bad : {"x86_64-linux-gnu.", "x86_64-linux-gnu.2", "x86_64-linux-gnu.1.0",
                               "x86_64-linux-gnu.abc", "arm64-apple-macos10.15", "arm64-apple-darwin19",
                               "x86_64-linux-ycxx.1.0", "wasm32-wasip1.1"}) {
    auto r = ast::parse_target(bad);
    check(!r.has_value() && r.error().kind != ast::TargetParseErrorKind::unknown_target,
          std::format("reject invalid/unsupported target version '{}'", bad));
  }

  // Config fingerprints separate environments and target versions.
  {
    pp::Config gnu_default;
    gnu_default.target = &ast::x86_64_linux;
    pp::Config gnu_228 = gnu_default;
    gnu_228.target_env = ast::TargetEnvironment::gnu;
    gnu_228.target_version = {2, 28, 0};
    pp::Config gnu_234 = gnu_228;
    gnu_234.target_version = {2, 34, 0};
    pp::Config linux_ycxx = gnu_default;
    linux_ycxx.target_env = ast::TargetEnvironment::ycxx;
    check(gnu_default.fingerprint() != gnu_228.fingerprint(), "gnu default vs 2.28 fingerprint");
    check(gnu_228.fingerprint() != gnu_234.fingerprint(), "gnu 2.28 vs 2.34 fingerprint");
    check(gnu_default.fingerprint() != linux_ycxx.fingerprint(), "gnu vs linux-ycxx fingerprint");

    pp::Config mac_default;
    mac_default.target = &ast::aarch64_darwin;
    pp::Config mac_13 = mac_default;
    mac_13.target_version = {13, 0, 0};
    pp::Config mac_14 = mac_default;
    mac_14.target_version = {14, 0, 0};
    check(mac_default.fingerprint() != mac_13.fingerprint(), "darwin default vs macOS 13 fingerprint");
    check(mac_13.fingerprint() != mac_14.fingerprint(), "macOS 13 vs 14 fingerprint");
  }

  // Predefined macros reflect environment and target version.
  {
    MemHost host;
    pp::Config ycxx_cfg;
    ycxx_cfg.target = &ast::x86_64_linux;
    ycxx_cfg.target_env = ast::TargetEnvironment::ycxx;
    pp::Session s_ycxx(host, ycxx_cfg);
    auto p_ycxx = pp::preprocess(s_ycxx,
                                 "#if !defined(__ycxx_linux__) || defined(__gnu_linux__) || !defined(__linux__)\n"
                                 "#error bad linux-ycxx macros\n"
                                 "#endif\n"
                                 "int ok = __ycxx_linux__;\n",
                                 "ycxx.cpp");
    check(p_ycxx.diags.empty() && text(p_ycxx.region) == "int ok = 1 ;", "linux-ycxx predefined macros");

    pp::Config gnu_cfg;
    gnu_cfg.target = &ast::x86_64_linux;
    gnu_cfg.target_env = ast::TargetEnvironment::gnu;
    gnu_cfg.target_version = {2, 28, 0};
    pp::Session s_gnu(host, gnu_cfg);
    auto p_gnu = pp::preprocess(s_gnu,
                                "#if !defined(__gnu_linux__) || __YCXX_TARGET_GLIBC_MAJOR__ != 2 || "
                                "__YCXX_TARGET_GLIBC_MINOR__ != 28\n"
                                "#error bad glibc version macros\n"
                                "#endif\n"
                                "int ok = __YCXX_TARGET_GLIBC_MINOR__;\n",
                                "gnu.cpp");
    check(p_gnu.diags.empty() && text(p_gnu.region) == "int ok = 28 ;", "glibc version predefined macros");

    pp::Config mac_cfg;
    mac_cfg.target = &ast::aarch64_darwin;
    mac_cfg.target_env = ast::TargetEnvironment::darwin;
    mac_cfg.target_version = {14, 2, 0};
    pp::Session s_mac(host, mac_cfg);
    auto p_mac = pp::preprocess(s_mac,
                                "#if __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ != 140200 || "
                                "__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__ != 140200\n"
                                "#error bad macOS version macros\n"
                                "#endif\n"
                                "int ok = __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__;\n",
                                "mac.cpp");
    check(p_mac.diags.empty() && text(p_mac.region) == "int ok = 140200 ;", "macOS version predefined macros");
  }
}

}  // namespace

int main() {
  includes();
  module_import_operands();
  reconstructed_header_whitespace();
  module_import_angle_arguments();
  header_unit_macros();
  header_unit_embed_queries();
  header_unit_parameter_spellings();
  included_module_imports();
  linux_system_includes();
  linux_stddef();
  explicit_and_relocated_resources();
  source_target();
  target_versioning_and_environments();
  c23_object_macro_spacing();
  object_like();
  function_like();
  expansion_names();
  conditionals();
  string_escape_locations();
  c_directive_comma();
  traces();
  reuse();
  roots_and_depth();
  incremental_equals_cold();
  embed_resources();
  for (const auto standard : {lex::SourceStandard::cxx26, lex::SourceStandard::c23}) {
    embed_directories(standard);
    embed_directory_encoding(standard);
  }
  c_embed_macro_rescanning();
  c_embed_parameter_spellings();
  c_embed_offset_profiles();
  nested_c_embed_resources();
  nested_c_embed_depth();
  nested_c_embed_operand_roles();
  balanced_conditional_probe_operands();
  has_builtin_source_standard();
  c23_attribute_operand();
  c23_attribute_macro_argument();
  has_builtin_expressions();
  marker_names();
  presumed_pragma_markers();
  escaped_line_names();
  file_macro_names();
  c23_pragma_text_encodings();
  c23_pragma_text_once_edits();
  spacing();
  pool();
  return unit::result("unit.pp");
}
