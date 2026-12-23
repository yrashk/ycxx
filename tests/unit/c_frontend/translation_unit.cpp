// Feed shared preprocessing token fixtures directly to the C analyzer.
import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.direct_int_call;
import ycxx.c23.direct_prototype;
import ycxx.c23.function_declarations;
import ycxx.c23.int_expression;
import ycxx.c23.int_return_body;
import ycxx.c23.translation_unit;
import ycxx.lex;
import ycxx.pp;
import ycxx.sema;
import ycxx.unit;

using namespace ycxx;
using unit::check;

namespace {

constexpr std::string_view internal_header = "/c23-unit/internal.h";
constexpr std::string_view internal_prototypes = "static int local_step(int value);\nstatic int spare(void);\n";

class HeaderHost final : public pp::Host {
public:
  std::optional<std::string> read(const std::string& path) override {
    if (path == "/c23-unit/api.h") return "extern int provider(void);\nstatic int helper(void);\n";
    if (path == "/c23-unit/call.h") return "extern int c23_probe(int left, int right);\n";
    if (path == "/c23-unit/types.h")
      return "typedef int Alias;\n#define DELTA_TYPE long\ntypedef DELTA_TYPE Delta;\n"
             "int accept(Alias, Delta);\n";
    if (path == "/c23-unit/sizeof-types.h")
      return "typedef unsigned long Size;\ntypedef Size Capacity;\n";
    if (path == internal_header) return std::string(internal_prototypes);
    return std::nullopt;
  }
};

bool advances_prototype(const c23::FunctionDeclarationGroup& before, c23::FunctionDeclarationGroup after,
                        ast::Loc first, ast::Loc second) {
  if (before.first.at != first || before.visible.at != first || after.visible.at != second) return false;
  after.visible.at = first;
  return before == after;
}

auto function_declarations(c23::FileScopeDeclarations&& declarations) {
  return std::move(declarations.functions);
}

ast::NodeId returned_expression(const ast::Interners& in, const c23::FunctionDefinition& definition) {
  const auto compound = in.ast.get<ast::Compound>(definition.body.tree);
  const auto stmt = in.ast.children(compound.stmts).back();
  return in.ast.get<ast::Return>(stmt.id).value.id;
}

template <class Problem>
bool has_return_problem(const c23::IntReturnBodyError& error, Problem expected) {
  const auto* problem = std::get_if<Problem>(&error.problem);
  return problem && *problem == expected;
}

// #4007 and #4019. N3096 §§6.2.1, 6.5.1, 6.5.2.2, 6.7.2.2 and 6.8.6.4.
// Adapt 4954f98fb and 44acc7fac to the common body expression path.
void body_enum_operands() {
  HeaderHost host;
  ast::Interners in;
  const auto& target = ast::x86_64_linux;
  constexpr auto path = "/c23-unit/enum-body.c";
  constexpr ast::ItemId item{1};
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region, ast::Compatibility mode = ast::Compatibility::spec) {
    return c23::analyze_translation_unit(in, target, mode, ast::seed(path), item, region, &arena);
  };
  constexpr std::string_view enum_call_source =
      "enum { Mode = 11, Next };\n"
      "#define SELECTED Mode\n"
      "int collect(int, unsigned long, const unsigned char *, int);\n"
      "int relay(const unsigned char *data, unsigned long amount) {\n"
      "  return collect(SELECTED, amount + 2UL, data, Next);\n"
      "}\n";
  const auto enum_call_input = pp::preprocess(session, enum_call_source, "/c23-unit/enum-call.c");
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    const auto call_facts = analyze(enum_call_input.region, mode);
    check(call_facts && call_facts->body_enumerators.size() == 2 &&
          call_facts->assertion_enumerators.empty(), "only the two call arguments bind enumerators");
    if (!call_facts) continue;
    const auto* parsed_enum_call = &call_facts->functions;
    check(enum_call_input.diags.empty() && parsed_enum_call->size() == 2 &&
          parsed_enum_call->back().definition, "visible enumerators can supply fixed int arguments in a mixed call");
    if (parsed_enum_call->size() != 2 || !parsed_enum_call->back().definition) continue;
    const auto& definition = *parsed_enum_call->back().definition;
    const auto result = returned_expression(in, definition);
    check(in.ast.is<ast::Call>(result), "the enum arguments use the ordinary direct call node");
    if (!in.ast.is<ast::Call>(result)) continue;
    const auto call = in.ast.get<ast::Call>(result);
    const auto arguments = in.ast.children(call.args);
    const auto int_type = ast::builtin(in, ast::Builtin::int_);
    check(call.function == parsed_enum_call->front().declaration.entity && call.info.type == int_type &&
          arguments.size() == 4, "retain the resolved prototype and all four arguments in source order");
    if (arguments.size() != 4) continue;
    check(in.ast.is<ast::Binary>(arguments[1].id) && in.ast.is<ast::ImplicitConversion>(arguments[2].id),
          "retain the adjacent wide expression and pointer read");
    for (const auto index : {0u, 3u}) {
      const auto& argument = arguments[index];
      check(in.ast.is<ast::Literal>(argument.id), "the enumerator contributes a typed integer constant");
      if (!in.ast.is<ast::Literal>(argument.id)) continue;
      const auto& literal = in.ast.get<ast::Literal>(argument.id);
      const auto site = enum_call_input.region.site(definition.begin + 2 + argument.at);
      const auto spelling = index == 0 ? "SELECTED" : "Next";
      check(literal.info.type == int_type && literal.info.category == ast::ValueCategory::prvalue &&
            literal.value == ast::int_value(in, target, int_type, index == 0 ? 11 : 12) &&
            in.ast.width(argument.id) == 1 && site.offset == enum_call_source.rfind(spelling),
            "each constant retains its int value and the written argument location, including the macro use");
    }
  }
  constexpr std::string_view enum_return_source =
      "enum { Error = -17, Ready = 6, Next };\n"
      "#define STATUS Error\n"
      "int probe(int input) { if (input == Ready) return STATUS; return Next + input; }\n";
  const auto enum_return_input = pp::preprocess(session, enum_return_source, "/c23-unit/enum-return.c");
  const auto enum_return_tu = analyze(enum_return_input.region, ast::Compatibility::spec).transform(function_declarations);
  check(enum_return_input.diags.empty() && enum_return_tu && enum_return_tu->size() == 1 &&
        enum_return_tu->front().definition, "resolve enum constants in the condition and both int returns");
  if (enum_return_tu && enum_return_tu->size() == 1 && enum_return_tu->front().definition) {
    const auto& definition = *enum_return_tu->front().definition;
    const auto& tree = in.ast;
    const auto int_type = ast::builtin(in, ast::Builtin::int_);
    const auto literal_is = [&](ast::NodeId node, std::int64_t value) {
      if (!tree.is<ast::Literal>(node)) return false;
      const auto literal = tree.get<ast::Literal>(node);
      return literal.info.type == int_type && literal.info.category == ast::ValueCategory::prvalue &&
          literal.value == ast::int_value(in, target, int_type, value) && tree.width(node) == 1;
    };
    const auto block = tree.get<ast::Compound>(definition.body.tree);
    const auto statements = tree.children(block.stmts);
    check(statements.size() == 2 && tree.is<ast::If>(statements.front().id),
          "the early enum return remains inside its if statement");
    if (statements.size() == 2 && tree.is<ast::If>(statements.front().id)) {
      const auto branch = tree.get<ast::If>(statements.front().id);
      const auto& region = enum_return_input.region;
      if (tree.is<ast::Return>(branch.then_.id)) {
        const auto value = tree.get<ast::Return>(branch.then_.id).value;
        const auto token = definition.begin + statements.front().at + branch.then_.at + value.at;
        check(literal_is(value.id, -17) && region.site(token).offset == enum_return_source.find("STATUS;") &&
              region.locs[token].expansion != 0, "the negative int enum keeps the early return's macro invocation span");
      } else {
        check(false, "the selected branch retains its return node");
      }
      if (tree.is<ast::ImplicitConversion>(branch.condition.id)) {
        const auto truth = tree.get<ast::ImplicitConversion>(branch.condition.id);
        const auto comparison = tree.is<ast::ImplicitConversion>(truth.operand.id)
            ? tree.get<ast::ImplicitConversion>(truth.operand.id).operand.id : ast::NodeId::none;
        check(truth.conversion == ast::ConversionKind::boolean && tree.is<ast::Binary>(comparison) &&
              tree.get<ast::Binary>(comparison).op == ast::BinaryOp::eq &&
              literal_is(tree.get<ast::Binary>(comparison).rhs.id, 6),
              "the condition compares the input against an int enum constant");
      } else {
        check(false, "the enum comparison feeds the ordinary conditional conversion");
      }
    }
    const auto returned = returned_expression(in, definition);
    check(tree.is<ast::Binary>(returned) && tree.get<ast::Binary>(returned).op == ast::BinaryOp::add &&
          literal_is(tree.get<ast::Binary>(returned).lhs.id, 7),
          "the fallthrough return uses the implicit next enumerator in int arithmetic");
  }

  constexpr std::string_view scopes =
      "enum { Mode = 11, Limit = 11 }; int take(int);\n"
      "int hidden(int Mode) { return take(Mode); }\n"
      "int loop(int n) { while (n < Limit) { int Mode = n; n = Mode + 1; } return take(Mode); }\n";
  const auto input = pp::preprocess(session, scopes, path);
  const auto unit = analyze(input.region);
  if (input.diags.empty() && unit && unit->body_enumerators.size() == 2) {
    const auto& references = unit->body_enumerators;
    const auto refers = [&](std::size_t index, std::string_view spelling) {
      const auto [use, declaration] = references[index];
      return input.region.site(use).offset == scopes.rfind(spelling) &&
             input.region.site(declaration).offset == scopes.find(spelling);
    };
    check(refers(0, "Limit") && refers(1, "Mode"),
          "equal values retain distinct bindings after parameter and block hiding");
  } else {
    check(false, "only the while test and post-block argument use file-scope enumerators");
  }
  const auto reject = [&](std::string_view code, std::string_view marker, auto problem) {
    const auto bad = pp::preprocess(session, code, path);
    const auto result = analyze(bad.region);
    const auto* error = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
    check(bad.diags.empty() && error && has_return_problem(*error, problem) && result.error().at.item == item &&
          bad.region.site(result.error().at.offset).offset == code.rfind(marker), code);
  };
  using CallProblem = c23::DirectIntCallProblem;
  reject("int take(int); int f(void) { return take(Later); } enum { Later };",
         "Later)", CallProblem::unsupported_argument);
  reject("enum { Mode = 11 }; int take(int); int f(int *Mode) { return take(Mode); }",
         "Mode", CallProblem::unsupported_argument);
  reject("enum { Mode = 11 }; int take(int,int); int f(void) { return take(Mode); }",
         ")", CallProblem::wrong_argument_count);
  reject("enum { Mode = 11 }; int f(void) { int Mode = Mode; return 0; }",
         "Mode", c23::IntReturnBodyProblem::self_initializer);
  reject("enum { Mode = 11 }; int take(int); int f(void) { int Mode = take(Mode); return 0; }",
         "Mode", c23::IntReturnBodyProblem::self_initializer);
  reject("enum { Mode = 11 }; int take(unsigned long); int f(void) { return take(Mode); }",
         "Mode", CallProblem::unsupported_argument);
  reject("enum Fixed : unsigned char { Mode }; int take(int); int f(void) { return take(Mode); }",
         "Mode", CallProblem::unsupported_argument);
  reject("enum Fixed : unsigned char { Mode }; int f(void) { return Mode; }",
         "Mode", c23::IntExpressionProblem::unsupported_fixed_enumerator_use);
  reject("int f(void) { return Later; } enum { Later };",
         "Later;", c23::IntExpressionProblem::unresolved_identifier);
}

// #3658 and #3825. N3096 §§6.2.1/7, 6.3.1.3, 6.5.4, 6.6/3–8 and 6.7.2.2/9–14.
// Adapt c11765d29 and 41dd72b86 to the ordinary integer expression reader.
void file_scope_enum_casts(const ast::Target& target) {
  using enum c23::TranslationUnitProblem;
  constexpr auto path = "/c23-unit/enum-casts.c";
  constexpr ast::ItemId item{1};
  constexpr auto source =
      "typedef unsigned int Storage; typedef const Storage Word; typedef unsigned char Byte;\n"
      "enum { Block = 64 * 1024, Capacity = (Word)((Block * 13) / 10), Next,\n"
      "       Narrow = (unsigned short)(Byte)257, Group = (Block) + 2,\n"
      "       Wraps = ((unsigned int)-1 + 1u) == 0, First = (Byte)255 + 2,\n"
      "       Flag = (bool)2, Signed = (signed char)2, Nested = (const Word volatile)(unsigned char)-1 };\n"
      "static_assert(_Generic(Capacity, int: 1, default: 0));\n";
  struct Rejected {
    std::string_view source;
    c23::TranslationUnitProblem problem;
    std::string_view anchor;
  };
  constexpr std::array rejected{
      Rejected{"enum { A = (unsigned int) };", invalid_enumerator_value, "}"},
      Rejected{"enum { A = Self + 1 };", invalid_enumerator_value, "Self"},
      Rejected{"enum { A = Later, Later = 2 };", invalid_enumerator_value, "Later"},
      Rejected{"enum { A = 1 || absent };", invalid_enumerator_value, "absent"},
      // N3096 §6.6/3 exempts the skipped call from the operator ban. The
      // operand restrictions for integer constant expressions in /8 still apply.
      Rejected{"int probe(void); enum { A = 0 && probe() };", invalid_enumerator_value, "probe()"},
      // sizeof yields an integer constant here. Its unevaluated call is deferred.
      Rejected{"int probe(void); enum { A = sizeof(probe()) };", unsupported_enumerator_value, "probe()"},
      Rejected{"enum { A = (unsigned int *)0 };", unsupported_enumerator_value, "("},
      // Valid wide values remain outside the int-representable subset.
      Rejected{"enum { A = 18446744073709551615ULL };", enumerator_out_of_range, "18446744073709551615ULL"},
      Rejected{"enum { A = (unsigned int)-1 };", enumerator_out_of_range, "("},
      Rejected{"enum { A = (unsigned)Future, Future = 3 };", invalid_enumerator_value, "Future"},
      Rejected{"enum { Self = (unsigned)Self };", invalid_enumerator_value, "Self"},
      Rejected{"extern int value; enum { A = (unsigned)value };", invalid_enumerator_value, "value"},
      Rejected{"int value(void); enum { A = (unsigned)value() };", invalid_enumerator_value, "value"},
  };
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    ast::Interners in;
    HeaderHost host;
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, ast::seed(path), item, region, &arena);
    };
    const auto input = pp::preprocess(session, source, path);
    const auto result = analyze(input.region);
    check(input.diags.empty() && result && result->enums.size() == 1 && result->static_assertions.size() == 1 &&
          result->objects.empty() && result->functions.empty(),
          "explicit unsigned casts preserve the ordinary C enum's declarations and named int constant types");
    if (result && result->enums.size() == 1) {
      constexpr std::array<std::int64_t, 10> values{65536, 85196, 85197, 1, 65538, 1, 257, 1, 2, 255};
      const auto int_type = ast::builtin(in, ast::Builtin::int_);
      check(std::ranges::equal(result->enums.front().sources, values, {}, &c23::FileScopeEnumeratorSource::value,
                               [&](std::int64_t value) { return ast::int_value(in, target, int_type, value); }),
            "evaluate the unsigned widths before the enum int range check and automatic successor");
    }
    constexpr std::string_view division = "enum { Error = 9 / 0 };";
    const auto bad = pp::preprocess(session, division, path);
    const auto failed = analyze(bad.region);
    const auto* evaluation = failed ? nullptr : std::get_if<c23::EnumeratorEvaluationError>(&failed.error().failure);
    check(bad.diags.empty() && evaluation && evaluation->detail == "division by zero" &&
          bad.region.site(failed.error().at.offset).offset == division.find('9'),
          "an evaluated division by zero diagnoses the beginning of its expression");
    for (const auto& sample : rejected) {
      const auto input = pp::preprocess(session, sample.source, path);
      const auto result = analyze(input.region);
      const auto* error = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
      const auto expression = sample.source.find('=');
      check(input.diags.empty() && error && *error == sample.problem && result.error().at.item == item &&
            input.region.site(result.error().at.offset).offset == sample.source.find(sample.anchor, expression),
            sample.source);
    }
  }
}

// N3096 §§6.5.7, 6.6 and 6.7.11. Ineligible operands, evaluated UB and
// a well-formed false predicate require different diagnostics.
void file_scope_assertions() {
  using Kind = c23::StaticAssertionError::Kind;
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  constexpr ast::ItemId item{1};
  const auto owner = ast::seed("/c23-unit/assertions.c");
  HeaderHost host;
  constexpr auto file = "/c23-unit/assertions.c";
  constexpr std::string_view valid =
      "static_assert(true, \"checked \" \"once\");\n"
      "_Static_assert(!false && -3 && (0xffffffffU + 1U == 0));\n"
      "static_assert(3 || (9 / 0));\n"
      "static_assert(sizeof(unsigned long long) == 8 && (1U << 31) == 0x80000000U);\n"
      "static_assert(sizeof((1, 9 / 0)) == sizeof(int));\n"
      "static_assert((1LL << 32) == 4294967296LL);\n"
      "static_assert(false ? (1 << 4294967296ULL) : (1 << 30));\n"
      "static_assert(1 || (2147483647 + 2));\n";
  // #3597. N3096 §§6.2.1/7, 6.6/7–8, 6.7.2.2/11,14 and 6.7.11.
  constexpr std::string_view enumerator_assertions =
      "struct survey_step;\n"
      "enum { survey_step = 11U, survey_next, spare = 11U };\n"
      "static_assert(survey_next - survey_step == 1);\n"
      "static_assert(survey_step - 12 < 0, \"enumerator arithmetic uses int\");\n"
      "static_assert(1 || spare / 0);\n";
  constexpr std::string_view enumerator_initializers =
      "typedef unsigned char Sample; struct Prior;\n"
      "enum { Prior = 1 + 2, Twice = Prior * 2 };\n"
      "enum { Mask = (1U << Twice), Negative = -3L + 2, Wrapped = 0ULL - 18446744073709551615ULL,\n"
      "       Selected = Prior ? (7 + sizeof(Sample)) : (9 / 0), Skipped = 1 || (9 / 0),\n"
      "       Truth = true, Letter = 'A', Next };\n"
      "static_assert(Next == 66 && Negative == -1);\n";
  struct RejectedAssertion {
    std::string_view source;
    Kind kind;
    std::string_view diagnostic;
    std::string_view anchor;
  };
  constexpr std::array rejected_assertions{
      RejectedAssertion{"static_assert(0, \"need a number\");", Kind::failed, "need a number", "0"},
      RejectedAssertion{"_Static_assert(false);", Kind::failed, "static assertion failed", "false"},
      RejectedAssertion{"static_assert(0, \"first\\nsecond\\033\");", Kind::failed, "first\\u{a}second\\u{1b}", "0"},
      RejectedAssertion{"static_assert(0 || (2147483647 + 2));", Kind::evaluation, "constant expression", "2147483647"},
      RejectedAssertion{"static_assert(1 && (9 / 0));", Kind::evaluation, "constant expression", "9"},
      RejectedAssertion{"static_assert(0 || (-3 << 1));", Kind::evaluation, "left shift of a negative signed value", "-3"},
      RejectedAssertion{"static_assert((4 << 30) || 1);", Kind::evaluation, "integer overflow", "4"},
      RejectedAssertion{"static_assert(1 << -1);", Kind::evaluation, "shift count", "1"},
      RejectedAssertion{"static_assert(1 << 32);", Kind::evaluation, "shift count", "1"},
      RejectedAssertion{"static_assert(1LL << 64);", Kind::evaluation, "shift count", "1LL"},
      RejectedAssertion{"static_assert(0 || (7U >> 4294967296ULL));", Kind::evaluation, "shift count", "7U"},
      RejectedAssertion{"static_assert(9U << 32ULL);", Kind::evaluation, "shift count", "9U"},
      RejectedAssertion{"_Static_assert(1 ? 2, 3 : 4);", Kind::unsupported, "constant expression", ","},
      RejectedAssertion{"_Static_assert(0 || (1, 2));", Kind::unsupported, "constant expression", ","},
      RejectedAssertion{"_Static_assert(1 && (1, 2));", Kind::unsupported, "constant expression", ","},
      RejectedAssertion{"_Static_assert(0 ? 1, missing : 2);", Kind::ineligible, "constant expression", "missing"},
      RejectedAssertion{"static_assert((1, 2));", Kind::unsupported, "constant expression", ","},
      RejectedAssertion{"int rows[]; static_assert(sizeof rows == 12); extern int rows[3];",
                        Kind::ineligible, "constant expression", "rows"},
      RejectedAssertion{"extern int rows[]; static_assert(sizeof (rows) == 12); int rows[3];",
                        Kind::ineligible, "constant expression", "(rows)"},
      RejectedAssertion{"int rows[3]; static_assert(rows[0]);", Kind::ineligible, "constant expression", "rows"},
      RejectedAssertion{"int value = 2; static_assert(1 || value);", Kind::ineligible, "constant expression", "value"},
      RejectedAssertion{"static_assert(1 || future_level); enum { future_level = 11 };",
                        Kind::ineligible, "constant expression", "future_level"},
      RejectedAssertion{"enum { gate_level = 11 }; static_assert(gate_level == 12, \"gate level changed\");",
                        Kind::failed, "gate level changed", "gate_level"}};
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, owner, item, region, &arena);
    };
    const auto source = pp::preprocess(session, valid, file);
    const auto accepted = analyze(source.region);
    check(source.diags.empty() && accepted && accepted->static_assertions.size() == 8 &&
          accepted->functions.empty() && accepted->objects.empty(),
          "accepted file-scope C assertions retain semantic declarations without native entities");
    if (accepted && accepted->static_assertions.size() == 8) {
      const auto [token, node] = accepted->static_assertions.front();
      const auto assertion = in.ast.get<ast::StaticAssert>(node);
      const bool has_message = in.values.is<ast::VString>(assertion.message);
      check(token == 0 && assertion.condition.at == 2 && has_message &&
            source.region.tokens[token + in.ast.width(node) - 1].kind == lex::Tk::semi,
            "keep the assertion's full source span, written condition and optional message");
      if (has_message) {
        const auto value = in.values.get<ast::VString>(assertion.message);
        constexpr std::array<ast::u32, 13> expected{'c','h','e','c','k','e','d',' ','o','n','c','e',0};
        check(std::ranges::equal(in.seqs.elements(value.units), expected),
              "preserve the decoded ordinary string and its terminator as a shared VString");
      }
    }

    // N3096 §§6.5.13–15, 6.6/3. A skipped comma stays inside the
    // conditional's middle arm even when a message follows the condition.
    for (const std::string_view input : {
             R"(_Static_assert(0 ? 1, 2 : 13, "selected");)",
             "_Static_assert(1 ? 0 ? 3, 4 : 1 : (5, 6));",
             "_Static_assert(1 || (1, 2));",
             "_Static_assert(!(0 && (1, 2)));",
             "_Static_assert(0 ? 1 ? 2, 3 : 4 : 1);"}) {
      const auto asserted = pp::preprocess(session, input, file);
      const auto result = analyze(asserted.region);
      check(asserted.diags.empty() && result && result->static_assertions.size() == 1, input);
    }

    // N3096 §§6.5.3.4, 6.5.4, 6.5.17 and 6.6. The discarded cast
    // contributes no value. The right operand supplies the unpromoted
    // character type and neither operand is evaluated by sizeof.
    constexpr std::string_view sized =
        "static_assert(sizeof((void)0, (char)1) == 1); "
        "_Static_assert(sizeof((void)(1 / 0), (short)1) == 2, \"unevaluated\"); "
        "int a[sizeof((void)0, (char)1)]; int bytes = sizeof((void)0, (char)1); "
        "int f(int n) { switch(n) { case sizeof((void)0, (char)1): return 42; default: return 0; } } "
        "unsigned long width(int n) { return sizeof((void)n++, (char)1); }";
    const auto tokens = pp::preprocess(session, sized, file);
    const auto unit = analyze(tokens.region);
    check(tokens.diags.empty() && unit && unit->static_assertions.size() == 2 && unit->objects.size() == 2 &&
          unit->functions.size() == 2 && unit->functions[0].definition && unit->functions[1].definition, sized);
    if (unit && unit->objects.size() == 2 && unit->functions.size() == 2 &&
        unit->functions[0].definition && unit->functions[1].definition) {
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      const auto bound = ast::int_value(in, target, target.size_type, 1);
      const auto one = ast::int_value(in, target, integer, 1);
      check(unit->objects[0].type == ast::array_of(in, target, integer, bound) &&
            unit->objects[1].initializer && unit->objects[1].initializer->value == one, sized);
      const auto& fn = *unit->functions[0].definition;
      const auto dispatch = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts).front();
      const auto selection = in.ast.get<ast::Switch>(dispatch.id);
      const auto first = in.ast.children(in.ast.get<ast::Compound>(selection.body.id).stmts).front();
      const auto label = in.ast.get<ast::Case>(first.id);
      const auto at = fn.begin + dispatch.at + selection.body.at + first.at;
      check(label.value == one && tokens.region.site(at).offset == sized.find("case") &&
            tokens.region.site(at + label.stmt.at).offset == sized.find("return 42"), sized);
      const auto width = returned_expression(in, *unit->functions[1].definition);
      check(in.ast.is<ast::Literal>(width) && in.ast.get<ast::Literal>(width).value == bound &&
            in.ast.width(width) == 13, "the complete sizeof expression folds away the unevaluated update");
    }
    for (const std::string_view code : {"static_assert(((void)0, (char)1));",
                                        "int a[((void)0, (char)1)];",
                                        "int bytes = ((void)0, (char)1);",
                                        "int f(int n) { switch(n) { case ((void)0, (char)1): return 42; } return 0; }"}) {
      const auto invalid = pp::preprocess(session, code, file);
      const auto rejected = analyze(invalid.region);
      check(invalid.diags.empty() && !rejected && rejected.error().at.item == item &&
            invalid.region.site(rejected.error().at.offset).offset == code.find("void"), code);
    }

    // The complete bound is visible to an assertion even when it came
    // from an extern following the first tentative declaration (#3789).
    for (const std::string_view input : {
             "int rows[]; extern int rows[3]; static_assert(sizeof rows == 12);",
             "extern int rows[3]; int rows[]; static_assert(sizeof ((rows)) == 3 * sizeof(int));",
             "extern int rows[]; extern int rows[3]; static_assert(sizeof(rows) == 12);"}) {
      const auto asserted = pp::preprocess(session, input, file);
      const auto result = analyze(asserted.region);
      check(asserted.diags.empty() && result && result->static_assertions.size() == 1, input);
    }

    // N3096 §§6.5.3.4 and 6.5.16.2/1. Even an unevaluated operand
    // must follow the active mode's compound-assignment constraints.
    {
      constexpr std::string_view input = "bool b; int x; static_assert(sizeof(b += &x) == 1);";
      const auto asserted = pp::preprocess(session, input, file);
      const auto result = analyze(asserted.region);
      if (mode == ast::Compatibility::spec) {
        const auto* error = result ? nullptr : std::get_if<c23::StaticAssertionError>(&result.error().failure);
        check(asserted.diags.empty() && error && error->kind == Kind::ineligible && result.error().at.item == item &&
              asserted.region.site(result.error().at.offset).offset == input.find("+="), input);
      } else {
        check(asserted.diags.empty() && result && result->objects.size() == 2 &&
              result->static_assertions.size() == 1, input);
      }
    }

    // Clang accepts a product that fits the corresponding unsigned type
    // (#3505, #3574). The shift still yields a signed value.
    for (const std::string_view input : {"static_assert(2 << 30);", "static_assert(3 << 30);",
                                         "static_assert((3 << 30) == -1073741824);", "static_assert(1LL << 63);"}) {
      const auto shifted = pp::preprocess(session, input, file);
      const auto result = analyze(shifted.region);
      if (mode == ast::Compatibility::clang) {
        check(shifted.diags.empty() && result && result->static_assertions.size() == 1, input);
      } else {
        const auto* error = result ? nullptr : std::get_if<c23::StaticAssertionError>(&result.error().failure);
        check(shifted.diags.empty() && error && error->kind == Kind::evaluation &&
              error->detail == "signed integer overflow" && result.error().at.item == item &&
              result.error().at.offset < shifted.region.size() &&
              shifted.region.site(result.error().at.offset).offset == input.find_first_of("123"), input);
      }
    }
    const auto enum_source = pp::preprocess(session, enumerator_assertions, file);
    const auto enum_result = analyze(enum_source.region);
    check(enum_source.diags.empty() && enum_result && enum_result->static_assertions.size() == 3 &&
          enum_result->enums.size() == 1 && enum_result->assertion_enumerators.size() == 4,
          "compile earlier int enumerators as signed constants and check names in a skipped operand");
    if (enum_result && enum_result->enums.size() == 1 && enum_result->assertion_enumerators.size() == 4) {
      const auto& enumeration = enum_result->enums.front();
      const auto& references = enum_result->assertion_enumerators;
      check(enumeration.sources.size() == 3 && enumeration.sources[0].value == enumeration.sources[2].value &&
            references[0].second == enumeration.sources[1].token &&
            references[1].second == enumeration.sources[0].token &&
            references[2].second == enumeration.sources[0].token &&
            references[3].second == enumeration.sources[2].token,
            "preserve distinct source bindings for equal-valued named constants");
      const auto first = enumerator_assertions.find("static_assert");
      const std::array sites{enumerator_assertions.find("survey_next", first),
                             enumerator_assertions.find("survey_step", first),
                             enumerator_assertions.rfind("survey_step"), enumerator_assertions.rfind("spare")};
      for (std::size_t i = 0; i < sites.size(); ++i) {
        const auto [use, declaration] = references[i];
        check(use > declaration && enum_source.region.site(use).offset == sites[i],
              "keep the source-ordered use token even for a skipped division");
      }
    }

    const auto initializer_input = pp::preprocess(session, enumerator_initializers, file);
    const auto initializers = analyze(initializer_input.region);
    check(initializer_input.diags.empty() && initializers && initializers->enums.size() == 2 &&
          initializers->static_assertions.size() == 1 && initializers->assertion_enumerators.size() == 2,
          "evaluate typed enum initializers using same-list values without attributing them to the following assertion");
    if (initializers && initializers->enums.size() == 2 && initializers->assertion_enumerators.size() == 2) {
      const auto int_type = ast::builtin(in, ast::Builtin::int_);
      const auto& earlier = initializers->enums.front().sources;
      check(earlier.size() == 2 && earlier[0].value == ast::int_value(in, target, int_type, 3) &&
            earlier[1].value == ast::int_value(in, target, int_type, 6),
            "the ordinary enumerator and the tag can share a spelling during same-list evaluation");
      const auto& members = initializers->enums[1].sources;
      constexpr std::array<std::int64_t, 8> values{64, -1, 1, 8, 1, 1, 65, 66};
      check(std::ranges::equal(members, values, {}, &c23::FileScopeEnumeratorSource::value,
                               [&](std::int64_t value) { return ast::int_value(in, target, int_type, value); }),
            "normalize evaluated signed, unsigned, bool and size_t values to C int after checking range");
      if (members.size() == values.size()) {
        const auto& references = initializers->assertion_enumerators;
        check(references[0].second == members[7].token && references[1].second == members[1].token,
              "retain the actual assertion's independent references to earlier constants");
      }
    }

    for (const auto& [input, expected, message, anchor] : rejected_assertions) {
      const auto bad_source = pp::preprocess(session, input, file);
      const auto rejected = analyze(bad_source.region);
      const auto* problem = rejected ? nullptr : std::get_if<c23::StaticAssertionError>(&rejected.error().failure);
      check(bad_source.diags.empty() && problem && problem->kind == expected &&
            c23::describe(rejected.error().failure).contains(message) && rejected.error().at.item == item,
            input);
      check(problem && rejected.error().at.offset < bad_source.region.size() &&
            bad_source.region.site(rejected.error().at.offset).offset == input.find(anchor, input.find('(')),
            std::format("C assertion error at {} in {}", anchor, input));
    }
    const auto malformed = pp::preprocess(session, "static_assert(1, 2);", file);
    const auto diagnostic = analyze(malformed.region);
    check(!diagnostic && diagnostic.error().at.offset == 4 &&
          c23::describe(diagnostic.error().failure).contains("ordinary string literal"),
          "reject an expression in place of the C assertion message at the written token");
  }
}

void direct_call_statements() {
  using enum c23::DirectIntCallProblem;
  constexpr auto file = "/c23-unit/direct-call-statement.c";
  constexpr ast::ItemId item{1};
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena)
        .transform(function_declarations);
  };
  for (const auto spelling : {std::string_view("int"), std::string_view("void")}) {
    const auto source = std::format("{} record_sample(int); "
        "int process_sample(int count) {{ record_sample(count); return count; }}", spelling);
    const auto input = pp::preprocess(session, source, file);
    const auto parsed = analyze(input.region);
    check(parsed && parsed->size() == 2 && parsed->back().definition,
          "admit one direct int or void call before a terminal return");
    if (!parsed || parsed->size() != 2 || !parsed->back().definition) continue;
    const auto& body = *parsed->back().definition;
    const auto statements = in.ast.children(in.ast.get<ast::Compound>(body.body.tree).stmts);
    if (statements.size() != 2 || !in.ast.is<ast::ExprStmt>(statements.front().id)) {
      check(false, "keep the direct call in one expression statement");
      continue;
    }
    const auto expression = in.ast.get<ast::ExprStmt>(statements.front().id).expr;
    const auto result = ast::builtin(in, spelling == "void" ? ast::Builtin::void_ : ast::Builtin::int_);
    check(expression.at == 0 && in.ast.is<ast::Call>(expression.id) &&
          in.ast.get<ast::Call>(expression.id).info.type == result &&
          in.ast.get<ast::Call>(expression.id).function == parsed->front().declaration.entity &&
          in.ast.width(statements.front().id) == 5 && in.ast.is<ast::Return>(statements.back().id) &&
          input.region.locs[body.begin + statements.front().at].offset == source.rfind("record_sample"),
          "retain the true result type, resolved callee and complete written statement extent");
  }

  // N3096 §§6.3.1.2–3, 6.3.2.1, 6.5.2.2 and 6.8.6.4. The parameter
  // object retains const, while the result and argument are unqualified.
  using B = ast::Builtin;
  using K = ast::ConversionKind;
  for (const auto& [spelling, kind] : std::array{
           std::pair{"char", B::char_}, std::pair{"signed char", B::signed_char},
           std::pair{"unsigned char", B::unsigned_char}, std::pair{"short", B::short_},
           std::pair{"unsigned short", B::unsigned_short}, std::pair{"bool", B::bool_},
           std::pair{"_Bool", B::bool_}}) {
    const auto text = std::format("{0} pass(const {0} x) {{ return x; }} "
                                  "{0} narrow(unsigned long n) {{ return n; }} "
                                  "int caller(unsigned long n) {{ pass(n); return pass(narrow(n)); }}", spelling);
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 3 && tu->front().definition &&
          (*tu)[1].definition && tu->back().definition, text);
    if (!tu || tu->size() != 3 || !tu->front().definition || !(*tu)[1].definition || !tu->back().definition) continue;
    const auto type = ast::builtin(in, kind);
    const auto wide = ast::builtin(in, B::unsigned_long);
    const auto slots = in.seqs.elements(tu->front().definition->body.locals);
    const auto read = in.ast.get<ast::ImplicitConversion>(returned_expression(in, *tu->front().definition));
    check(slots.size() == 1 && slots[0].type == ast::with_cv(type, ast::Cv::const_) &&
          read.conversion == K::lvalue_to_rvalue && read.info.type == type &&
          in.ast.get<ast::LocalRef>(read.operand.id).local == 0, text);
    const auto converted = [&](ast::NodeId id) {
      const auto result = in.ast.get<ast::ImplicitConversion>(id);
      const auto source = in.ast.get<ast::ImplicitConversion>(result.operand.id);
      check(result.info.type == type && result.conversion == (kind == B::bool_ ? K::boolean : K::integral) &&
            source.conversion == K::lvalue_to_rvalue && source.info.type == wide, text);
    };
    converted(returned_expression(in, *(*tu)[1].definition));
    const auto& caller = *tu->back().definition;
    const auto statements = in.ast.children(in.ast.get<ast::Compound>(caller.body.tree).stmts);
    const auto discard = in.ast.get<ast::ExprStmt>(statements.front().id).expr;
    const auto call = in.ast.get<ast::Call>(discard.id);
    const auto args = in.ast.children(call.args);
    check(call.info.type == type && call.function == tu->front().declaration.entity &&
          args.size() == 1 && args[0].at == 2 && in.ast.width(discard.id) == 4, text);
    if (args.size() == 1) converted(args[0].id);
    const auto widen = in.ast.get<ast::ImplicitConversion>(returned_expression(in, caller));
    const auto outer = in.ast.get<ast::Call>(widen.operand.id);
    const auto nested = in.ast.children(outer.args);
    check(widen.info.type == ast::builtin(in, B::int_) && widen.conversion == K::integral &&
          outer.info.type == type && nested.size() == 1 && in.ast.is<ast::Call>(nested[0].id) &&
          in.ast.get<ast::Call>(nested[0].id).function == (*tu)[1].declaration.entity,
          "a matching nested result passes unchanged before the final conversion to int");
  }

  // N3096 §§6.3.2.1–2, 6.5.4, 6.5.17. A written cast discards
  // the value after lvalue conversion and accounts for its three tokens.
  {
    constexpr std::string_view text =
        "int tick(void); int f(void *const p, const unsigned short s, int n) { "
        "(void)p, (void)s; (void)n++; tick(); (void)tick(); return (void)++n, n; }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (tu && tu->size() == 2 && tu->back().definition) {
      const auto& fn = *tu->back().definition;
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      const auto integer = ast::builtin(in, B::int_);
      const auto discarded = [&](ast::NodeId id) {
        const auto cast = in.ast.get<ast::ImplicitConversion>(id);
        check(cast.conversion == K::to_void && ast::is_void(in, cast.info.type) && cast.operand.at == 3 &&
              in.ast.width(id) == 3 + in.ast.width(cast.operand.id), text);
        return cast.operand.id;
      };
      check(stmts.size() == 5, text);
      if (stmts.size() == 5) {
        const auto expression = [&](unsigned i) { return in.ast.get<ast::ExprStmt>(stmts[i].id).expr.id; };
        const auto chain = in.ast.get<ast::OrderedBinary>(expression(0));
        check(chain.op == ast::OrderedOp::comma && ast::is_void(in, chain.info.type) &&
              chain.lhs.at == 0 && chain.rhs.at == 5 && in.ast.width(stmts[0].id) == 10, text);
        const auto parameter = [&](ast::Child child, unsigned slot, ast::QualType type) {
          const auto read = in.ast.get<ast::ImplicitConversion>(discarded(child.id));
          const auto ref = in.ast.get<ast::LocalRef>(read.operand.id);
          check(read.conversion == K::lvalue_to_rvalue && read.info.type == type && read.operand.at == 0 &&
                ref.local == slot && ref.info.type == ast::with_cv(type, ast::Cv::const_) &&
                ref.info.category == ast::ValueCategory::lvalue && in.ast.width(child.id) == 4, text);
        };
        parameter(chain.lhs, 0, ast::pointer_to(in, ast::builtin(in, B::void_)));
        parameter(chain.rhs, 1, ast::builtin(in, B::unsigned_short));
        for (const auto id : {expression(2), discarded(expression(3))}) {
          const auto call = in.ast.get<ast::Call>(id);
          check(call.function == tu->front().declaration.entity && call.info.type == integer &&
                in.ast.width(id) == 3, "the call retains its ABI result under an explicit discard");
        }
        const auto result = in.ast.get<ast::OrderedBinary>(returned_expression(in, fn));
        check(result.op == ast::OrderedOp::comma && result.info.type == integer && result.rhs.at == 6, text);
        for (const auto& [id, op] : std::array{std::pair{expression(1), ast::UnaryOp::post_inc},
                                              std::pair{result.lhs.id, ast::UnaryOp::pre_inc}}) {
          const auto step = in.ast.get<ast::Unary>(discarded(id));
          check(step.op == op && step.info.type == integer && in.ast.width(id) == 5 &&
                in.ast.get<ast::LocalRef>(step.operand.id).local == 2, text);
        }
      }
    }
  }

  // N3096 §§6.3.2.2, 6.5.1, 6.5.17. Grouping a discarded void
  // expression retains its type, sequence and each written pair of parentheses.
  {
    constexpr std::string_view text =
        "void step(void); int f(int n) { ((step())); (((void)n)); "
        "for ((step()); n; ((void)n--)) (n, step()); return ((void)n), (step()), n; }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (tu && tu->size() == 2 && tu->back().definition) {
      const auto& fn = *tu->back().definition;
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      const auto nothing = ast::builtin(in, B::void_);
      const auto ungroup = [&](ast::NodeId id) {
        const auto group = in.ast.get<ast::Paren>(id);
        check(group.info.type == nothing && group.info.category == ast::ValueCategory::prvalue &&
              group.operand.at == 1 && in.ast.width(id) == in.ast.width(group.operand.id) + 2, text);
        return group.operand.id;
      };
      check(stmts.size() == 4, text);
      if (stmts.size() == 4) {
        const auto expr = [&](ast::NodeId id) { return in.ast.get<ast::ExprStmt>(id).expr.id; };
        const auto grouped_call = ungroup(expr(stmts[0].id));
        const auto call = ungroup(grouped_call);
        const auto grouped_cast = ungroup(expr(stmts[1].id));
        const auto cast = in.ast.get<ast::ImplicitConversion>(ungroup(grouped_cast));
        check(in.ast.get<ast::Call>(call).function == tu->front().declaration.entity &&
              in.ast.get<ast::Call>(call).info.type == nothing && in.ast.width(grouped_call) == 5 &&
              cast.info.type == nothing && cast.conversion == K::to_void && cast.operand.at == 3 &&
              in.ast.get<ast::ImplicitConversion>(cast.operand.id).conversion == K::lvalue_to_rvalue, text);
        const auto loop = in.ast.get<ast::For>(stmts[2].id);
        const auto update = in.ast.get<ast::ImplicitConversion>(ungroup(loop.increment.id));
        const auto body = in.ast.get<ast::OrderedBinary>(ungroup(expr(loop.body.id)));
        check(expr(loop.init.id) == grouped_call && update.conversion == K::to_void && update.operand.at == 3 &&
              in.ast.get<ast::Unary>(update.operand.id).op == ast::UnaryOp::post_dec &&
              input.region.site(fn.begin + stmts[2].at + loop.increment.at).offset == text.find("((void)n--"), text);
        check(body.op == ast::OrderedOp::comma && body.info.type == nothing && body.rhs.at == 2 &&
              body.rhs.id == call && in.ast.get<ast::ImplicitConversion>(body.lhs.id).conversion == K::to_void, text);
        const auto result = in.ast.get<ast::OrderedBinary>(returned_expression(in, fn));
        const auto prefix = in.ast.get<ast::OrderedBinary>(result.lhs.id);
        check(prefix.op == ast::OrderedOp::comma && prefix.info.type == nothing && prefix.lhs.id == grouped_cast &&
              prefix.rhs.id == grouped_call && prefix.rhs.at == 7 &&
              result.op == ast::OrderedOp::comma && result.info.type == ast::builtin(in, B::int_) &&
              result.rhs.at == 13 && input.region.site(fn.begin + stmts[3].at + 1 + result.rhs.at).offset ==
                  text.rfind("n;"), text);
      }
    }
  }

  // N3096 §§6.5.15, 6.5.17. The first comma belongs to the selected
  // arm. The last comma sequences the entire void conditional before n.
  {
    constexpr std::string_view text =
        "void left(void); void right(void); int f(int n) { "
        "n ? left(), right() : (void)n++; return ((n ? (left()) : n ? right() : (void)n)), n; }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 3 && tu->back().definition, text);
    if (tu && tu->size() == 3 && tu->back().definition) {
      const auto& fn = *tu->back().definition;
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      const auto nothing = ast::builtin(in, B::void_);
      const auto branch = [&](ast::NodeId id, ast::u32 otherwise) {
        const auto choice = in.ast.get<ast::Conditional>(id);
        check(choice.info.type == nothing && choice.info.category == ast::ValueCategory::prvalue &&
              choice.condition.at == 0 && choice.then_.at == 2 && choice.else_.at == otherwise &&
              in.ast.get<ast::ImplicitConversion>(choice.condition.id).conversion == K::boolean, text);
        return choice;
      };
      const auto ungroup = [&](ast::NodeId id) {
        const auto group = in.ast.get<ast::Paren>(id);
        check(group.info.type == nothing && group.operand.at == 1, text);
        return group.operand.id;
      };
      check(stmts.size() == 2, text);
      if (stmts.size() == 2) {
        const auto effect = in.ast.get<ast::ExprStmt>(stmts.front().id).expr;
        const auto first = branch(effect.id, 10);
        const auto calls = in.ast.get<ast::OrderedBinary>(first.then_.id);
        const auto cast = in.ast.get<ast::ImplicitConversion>(first.else_.id);
        check(in.ast.width(effect.id) == 15 && calls.op == ast::OrderedOp::comma && calls.info.type == nothing &&
              calls.lhs.at == 0 && calls.rhs.at == 4 &&
              in.ast.get<ast::Call>(calls.lhs.id).function == tu->front().declaration.entity &&
              in.ast.get<ast::Call>(calls.rhs.id).function == (*tu)[1].declaration.entity &&
              cast.conversion == K::to_void && cast.operand.at == 3 &&
              in.ast.get<ast::Unary>(cast.operand.id).op == ast::UnaryOp::post_inc &&
              input.region.site(fn.begin + stmts[0].at + effect.at + first.else_.at).offset ==
                  text.find("(void)n++"), text);
        const auto result = in.ast.get<ast::OrderedBinary>(returned_expression(in, fn));
        const auto outer = branch(ungroup(ungroup(result.lhs.id)), 8);
        const auto inner = branch(outer.else_.id, 6);
        check(result.op == ast::OrderedOp::comma && result.info.type == ast::builtin(in, B::int_) &&
              result.rhs.at == 23 && ungroup(outer.then_.id) == calls.lhs.id && inner.then_.id == calls.rhs.id &&
              in.ast.get<ast::ImplicitConversion>(inner.else_.id).conversion == K::to_void &&
              input.region.site(fn.begin + stmts[1].at + 1 + result.rhs.at).offset == text.rfind("n;"), text);
      }
    }
  }

  // N3096 §§6.5.2.2, 6.5.17. A comma between arguments belongs
  // to the call. Only the comma after the call sequences two effects.
  {
    constexpr std::string_view text =
        "int pair(int,int); void record(int); int f(int n) { "
        "for (pair(n,0), record(n); n; --n, pair(n,1)) record(n), n=pair(n,0); return n; }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 3 && tu->back().definition, text);
    if (tu && tu->size() == 3 && tu->back().definition) {
      const auto& fn = *tu->back().definition;
      const auto statements = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      const auto loop = in.ast.get<ast::For>(statements.front().id);
      const auto init = in.ast.get<ast::OrderedBinary>(in.ast.get<ast::ExprStmt>(loop.init.id).expr.id);
      const auto step = in.ast.get<ast::OrderedBinary>(loop.increment.id);
      const auto body = in.ast.get<ast::OrderedBinary>(in.ast.get<ast::ExprStmt>(loop.body.id).expr.id);
      const auto check_pair = [&](ast::NodeId id) {
        const auto call = in.ast.get<ast::Call>(id);
        const auto args = in.ast.children(call.args);
        check(call.function == tu->front().declaration.entity && call.info.type == ast::builtin(in, ast::Builtin::int_) &&
              in.ast.width(id) == 6 && args.size() == 2 && args[0].at == 2 && args[1].at == 4,
              "both arguments stay inside the six-token call");
      };
      for (const auto child : {init.lhs, step.rhs}) {
        const auto discarded = in.ast.get<ast::ImplicitConversion>(child.id);
        check(discarded.conversion == ast::ConversionKind::to_void && discarded.operand.at == 0,
              "a discarded integer call retains its result type below the conversion");
        check_pair(discarded.operand.id);
      }
      for (const auto child : {init.rhs, body.lhs}) {
        const auto call = in.ast.get<ast::Call>(child.id);
        check(call.function == (*tu)[1].declaration.entity && ast::is_void(in, call.info.type) &&
              in.ast.width(child.id) == 4, "a void call needs no conversion");
      }
      const auto store = in.ast.get<ast::ImplicitConversion>(body.rhs.id);
      check_pair(in.ast.get<ast::ScalarAssign>(store.operand.id).rhs.id);
      check(init.rhs.at == 7 && step.rhs.at == 3 && body.rhs.at == 5,
            "locate the next effect after the complete preceding expression");
    }
  }

  // N3096 §§6.5.2.1–4, 6.5.16–17. Each update owns one lvalue.
  // Its two calls are unsequenced operands of pointer addition.
  {
    constexpr std::string_view text =
        "int *base(void); int index(void); void tick(void); void f(int n) { "
        "base(); base()[index()] = 7; base()[index()] += 3; base()[index()]++; "
        "for (; n; tick(), base()[index()]--) --n; }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 4 && tu->back().definition, text);
    if (tu && tu->size() == 4 && tu->back().definition) {
      const auto& fn = *tu->back().definition;
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      const auto integer = ast::builtin(in, B::int_);
      const auto pointer = ast::pointer_to(in, integer);
      const auto call_is = [&](ast::NodeId id, unsigned callee, ast::QualType type) {
        if (!in.ast.is<ast::Call>(id)) return false;
        const auto call = in.ast.get<ast::Call>(id);
        return call.function == (*tu)[callee].declaration.entity && call.info.type == type &&
               in.ast.children(call.args).empty() && in.ast.width(id) == 3;
      };
      const auto check_target = [&](ast::Child object) {
        const auto deref = in.ast.get<ast::Unary>(object.id);
        check(object.at == 0 && in.ast.width(object.id) == 8 && deref.op == ast::UnaryOp::deref &&
              deref.info.type == integer && deref.info.category == ast::ValueCategory::lvalue &&
              in.ast.is<ast::Binary>(deref.operand.id), text);
        if (!in.ast.is<ast::Binary>(deref.operand.id)) return;
        const auto address = in.ast.get<ast::Binary>(deref.operand.id);
        check(address.op == ast::BinaryOp::add && address.info.type == pointer &&
              address.lhs.at == 0 && address.rhs.at == 4 && call_is(address.lhs.id, 0, pointer) &&
              call_is(address.rhs.id, 1, integer), "one base call and one index call form the target address");
      };
      const auto discarded = [&](ast::NodeId id) {
        const auto cast = in.ast.get<ast::ImplicitConversion>(id);
        check(cast.conversion == K::to_void && cast.operand.at == 0, text);
        return cast.operand.id;
      };
      check(stmts.size() == 5, text);
      if (stmts.size() == 5) {
        const auto expression = [&](unsigned i) { return in.ast.get<ast::ExprStmt>(stmts[i].id).expr.id; };
        check(call_is(expression(0), 0, pointer), "the standalone pointer call retains its ABI result");
        for (unsigned i : {1u, 2u}) {
          const auto store = in.ast.get<ast::ScalarAssign>(discarded(expression(i)));
          check(store.op == (i == 1 ? ast::AssignOp::assign : ast::AssignOp::add) &&
                store.info.type == integer && store.computation == integer && store.rhs.at == 9 &&
                in.ast.is<ast::Literal>(store.rhs.id), "the compound store has no second target read on its RHS");
          check_target(store.lhs);
        }
        const auto loop = in.ast.get<ast::For>(stmts[4].id);
        const auto comma = in.ast.get<ast::OrderedBinary>(loop.increment.id);
        check(comma.op == ast::OrderedOp::comma && comma.rhs.at == 4 &&
              call_is(comma.lhs.id, 2, ast::builtin(in, B::void_)), text);
        for (const auto& [id, op] : std::array{std::pair{expression(3), ast::UnaryOp::post_inc},
                                              std::pair{comma.rhs.id, ast::UnaryOp::post_dec}}) {
          const auto step = in.ast.get<ast::Unary>(discarded(id));
          check(step.op == op && step.info.type == integer && step.info.category == ast::ValueCategory::prvalue, text);
          check_target(step.operand);
        }
      }
    }
  }

  // N3096 §§6.3.2.1, 6.5.2.1–2, 6.5.15, 6.5.17 and 6.7.10.
  // Only the outer commas terminate declarators and call arguments.
  {
    constexpr std::string_view text =
        "int tick(void); int pair(int,int); int run(const int n, const int *p) { "
        "int a = n ? 1, n : 0, b = (n, p)[0, a], c = pair((tick(), b), n); "
        "return tick(), n; }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 3 && tu->back().definition, text);
    if (tu && tu->size() == 3 && tu->back().definition) {
      const auto& fn = *tu->back().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      const auto qualified = ast::with_cv(integer, ast::Cv::const_);
      const auto result = in.ast.get<ast::OrderedBinary>(returned_expression(in, fn));
      const auto discarded = in.ast.get<ast::ImplicitConversion>(result.lhs.id);
      const auto read = in.ast.get<ast::ImplicitConversion>(result.rhs.id);
      const auto ref = in.ast.get<ast::LocalRef>(read.operand.id);
      check(result.op == ast::OrderedOp::comma && result.info.category == ast::ValueCategory::prvalue &&
            result.info.type == integer && result.rhs.at == 4 &&
            discarded.conversion == ast::ConversionKind::to_void &&
            in.ast.get<ast::Call>(discarded.operand.id).function == tu->front().declaration.entity &&
            read.conversion == ast::ConversionKind::lvalue_to_rvalue && read.info.type == integer &&
            ref.info.type == qualified && ref.local == 0, "read the const object after the call, yielding an int value");
      check(slots.size() == 5, "two parameters and exactly three initialized declarators");
      if (slots.size() == 5) {
        const auto init = [&](unsigned i) { return in.ast.get<ast::LocalVar>(slots[i].decl).init.id; };
        const auto choice = in.ast.get<ast::Conditional>(init(2));
        check(in.ast.get<ast::OrderedBinary>(choice.then_.id).op == ast::OrderedOp::comma &&
              choice.else_.at == 6, "only the middle operand consumes the comma in a conditional initializer");
        const auto load = in.ast.get<ast::ImplicitConversion>(init(3));
        const auto element = in.ast.get<ast::Unary>(load.operand.id);
        const auto address = in.ast.get<ast::Binary>(element.operand.id);
        const auto base = in.ast.get<ast::Paren>(address.lhs.id);
        const auto pointer = in.ast.get<ast::OrderedBinary>(base.operand.id);
        const auto index = in.ast.get<ast::OrderedBinary>(address.rhs.id);
        check(pointer.op == ast::OrderedOp::comma && pointer.info.type == ast::pointer_to(in, qualified) &&
              pointer.info.category == ast::ValueCategory::prvalue && element.info.type == qualified &&
              index.op == ast::OrderedOp::comma && index.info.type == integer && address.rhs.at == 6,
              "the pointer and subscript sequences preserve the pointee and index types");
        const auto call = in.ast.get<ast::UnsequencedCall>(init(4));
        const auto args = in.ast.children(call.args);
        check(args.size() == 2 && args[0].at == 2 && args[1].at == 10 &&
              in.ast.get<ast::OrderedBinary>(in.ast.get<ast::Paren>(args[0].id).operand.id).op == ast::OrderedOp::comma,
              "the inner call is sequenced within the first argument, independently of the sibling argument");
      }
    }
  }

  // N3096 §6.5.1.1. The controller and skipped associations contribute
  // no effects to an enclosing call, even when default precedes the match.
  for (const bool selected_update : {false, true}) {
    const auto text = std::format("int pair(int,int); int run(int x, int y) {{ "
                                  "return pair(_Generic(x++, default: x=17, int: {}), y); }}",
                                  selected_update ? "++x" : "9");
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (!tu || tu->size() != 2 || !tu->back().definition) continue;
    const auto result = returned_expression(in, *tu->back().definition);
    if (selected_update) {
      check(in.ast.is<ast::UnsequencedCall>(result), text);
      if (!in.ast.is<ast::UnsequencedCall>(result)) continue;
      const auto args = in.ast.children(in.ast.get<ast::UnsequencedCall>(result).args);
      if (args.size() != 2 || !in.ast.is<ast::Paren>(args.front().id)) {
        check(false, "the selected update belongs to the first argument");
        continue;
      }
      const auto selected = in.ast.get<ast::Paren>(args.front().id);
      check(selected.form == ast::GroupingForm::generic_selection && selected.operand.at == 13 &&
            in.ast.is<ast::Unary>(selected.operand.id) &&
            in.ast.get<ast::Unary>(selected.operand.id).op == ast::UnaryOp::pre_inc,
            "only the selected prefix update survives under the grouping node");
    } else {
      check(in.ast.is<ast::Call>(result), "discarded updates leave the ordinary effect-free argument path");
    }
  }
  {
    const auto text = "int run(const unsigned char kind, int x, int y) { "
                      "return _Generic(kind, int: x, unsigned char: y) = 7; }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (tu && tu->size() == 1 && tu->front().definition) {
      const auto result = returned_expression(in, *tu->front().definition);
      check(in.ast.is<ast::ScalarAssign>(result), "the selected lvalue is a modifiable assignment target");
      if (in.ast.is<ast::ScalarAssign>(result)) {
        const auto lhs = in.ast.get<ast::ScalarAssign>(result).lhs;
        const auto group = in.ast.get<ast::Paren>(lhs.id);
        check(group.info.category == ast::ValueCategory::lvalue && group.operand.at == 11 &&
              in.ast.get<ast::LocalRef>(group.operand.id).local == 2,
              "controller conversion drops const without promoting the narrow integer");
      }
    }
  }

  // N3096 §§6.5/2, 6.5.2.2, 6.5.3.4. Inspect the conflicting
  // arguments only as AST. There is no defined execution result to test.
  for (const bool evaluated : {true, false}) {
    const auto text = std::format("int pair(int,int); int run(int x) {{ return pair({}, x); }}",
                                  evaluated ? "x=1" : "sizeof(x=1)");
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (!tu || tu->size() != 2 || !tu->back().definition) continue;
    const auto result = returned_expression(in, *tu->back().definition);
    if (evaluated) {
      check(in.ast.is<ast::UnsequencedCall>(result), "a sibling read must not be ordered after an assignment");
      if (!in.ast.is<ast::UnsequencedCall>(result)) continue;
      const auto args = in.ast.children(in.ast.get<ast::UnsequencedCall>(result).args);
      check(args.size() == 2 && args[0].at == 2 && args[1].at == 6 &&
            in.ast.is<ast::ScalarAssign>(args[0].id) && in.ast.is<ast::ImplicitConversion>(args[1].id),
            "the assignment stops at the argument separator");
    } else {
      check(in.ast.is<ast::Call>(result), "an unevaluated assignment adds no argument effect");
    }
  }

  const auto reject = [&](std::string_view text, auto reason, std::size_t offset) {
    const auto input = pp::preprocess(session, text, file);
    const auto parsed = analyze(input.region);
    const auto* error = parsed ? nullptr : std::get_if<c23::IntReturnBodyError>(&parsed.error().failure);
    check(error && has_return_problem(*error, reason) && parsed.error().at.item == item &&
          input.region.locs[parsed.error().at.offset].offset == offset, text);
  };
  {
    using Problem = c23::IntExpressionProblem;
    for (const std::string_view text : {"void step(void); void f(int n) { n ? step() : n; }",
                                        "void step(void); void f(int n) { n ? n : step(); }",
                                        "void f(int n) { n ? ((void)n) : n++; }",
                                        "int f(int n) { return n ? 1 : (void)n; }"})
      reject(text, Problem::invalid_void_conditional, text.find('?'));
    for (const std::string_view text : {"void step(void); int f(int n) { return n ? step() : step(); }",
                                        "int f(int n) { return n ? (void)n : (void)0; }",
                                        "void step(void); void f(int n) { if (n ? step() : step()) n++; }"})
      reject(text, Problem::unsupported_token, text.find('?'));
    constexpr std::string_view suffix = "void step(void); void f(int n) { n ? step() : step() + 1; }";
    reject(suffix, unsupported_prototype, suffix.rfind("step"));
    constexpr std::string_view cast = "void step(void); void f(int n) { n ? step() : (void)n + 1; }";
    reject(cast, Problem::unsupported_body_int_cast_type, cast.rfind("void"));

    for (const auto depth : {8u, 129u}) {
      std::string text = "void step(void); int f(int n) { return ";
      for (unsigned i = 0; i < depth; ++i) text += "n ? step() : ";
      text += "step(), n; }";
      const auto input = pp::preprocess(session, text, file);
      const auto result = analyze(input.region);
      if (depth == 8) {
        check(input.diags.empty() && result && result->size() == 2 && result->back().definition, text);
      } else {
        const auto* error = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
        check(input.diags.empty() && error && has_return_problem(*error, Problem::nested_too_deeply),
              "nested void conditional arms respect the expression depth limit");
      }
    }
  }
  {
    std::string chain = "int f(int n) { (void)n";
    for (unsigned i = 1; i < 128; ++i) chain += ", (void)n";
    const auto full = chain + "; return n; }";
    const auto input = pp::preprocess(session, full, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition,
          "128 explicit discards fit the statement comma budget");
    reject(chain + ", (void)n; return n; }", c23::IntReturnBodyProblem::too_many_comma_operands, chain.size());
    constexpr std::string_view qualified = "void f(volatile int n) { (void)n; }";
    reject(qualified, c23::IntReturnBodyProblem::unsupported_parameter_type, qualified.find("volatile"));
    for (const std::string_view text : {"int f(int n) { return (void)n; }",
                                        "int f(int n) { return 1 + (void)n; }",
                                        "int f(int n) { return n, (void)n; }",
                                        "int f(int n) { if ((void)n) return 1; return 0; }"})
      reject(text, c23::IntExpressionProblem::unsupported_body_int_cast_type, text.find("void"));
    constexpr std::string_view argument = "int take(int,int); int f(int n) { return take((void)n, n); }";
    reject(argument, unsupported_argument, argument.find("void"));
  }
  {
    // N3096 §6.5.1.1/2. A call must preserve the nested association diagnostic.
    constexpr std::string_view duplicate =
        "int take(int); int f(void) { return take(_Generic(1, int: 2, signed int: 3)); }";
    reject(duplicate, c23::IntExpressionProblem::duplicate_generic_type, duplicate.find("signed"));
    constexpr std::string_view discarded =
        "int take(int); void f(void) { take(_Generic(1, int: 2, signed int: 3)); }";
    reject(discarded, c23::IntExpressionProblem::duplicate_generic_type, discarded.find("signed"));
    constexpr std::string_view arms = "void check(int *p) {\n    1 ? p : 1;\n}";
    reject(arms, c23::IntExpressionProblem::invalid_pointer_conditional, arms.find('?'));
    constexpr std::string_view frozen = "int f(const unsigned short n) { return n=1; }";
    reject(frozen, c23::IntExpressionProblem::invalid_assignment_target, frozen.find('='));
    constexpr std::string_view arity = "bool check(bool); int f(void) { return check(); }";
    reject(arity, wrong_argument_count, arity.rfind(')'));
  }
  // N3096 §§6.5.2.1, 6.5.3.2, 6.5.16.1–2. Keep the same
  // modifiable-lvalue rules in discarded and value-producing assignments.
  for (const auto text : {"int f(int *p) { return p[0]=1; }",
                          "int f(int *p) { return *p=1; }",
                          "void f(int *const p) { *p = 2; (*p) = 3; }",
                          "void f(int *p, int i) { p[i++] = 1; }",
                          "int f(int *p, int y) { p[0] = (y=2); return y; }",
                          "int f(int *p, int y) { p[y=0] = 2; return y; }",
                          "int next(void); void f(int *p) { p[next()] = 1; }",
                          "void f(unsigned char *p) { p[1] = 1; *p = 511; }",
                          "int f(int *p, int i) { *(p + i) += 1; (*p) += 3; return *p; }",
                          "void f(unsigned char *p) { (*p) += 1; }",
                          "void f(char *p) { p[1] += 1; }",
                          "void f(int *p, int *q) { *p += *q++; }",
                          "void f(int *p, int *q) { p[0] += *q++; }",
                          "void f(int *p, int *q) { p += *q++; }",
                          "void f(int *p, int i) { p[i++] += 1; }",
                          "void f(int *p) { *p++ += 1; }",
                          "void f(int *p, int y) { *p += y++; }",
                          "void f(int n, int m) { n += ++m; }",
                          "void f(int *p, int n) { n += *p++ + 1; }",
                          "void f(int *p, int n) { n += *p--; }",
                          "int next(void); void f(int *p) { p[next()] -= 1; }",
                          "int next(void); void f(int *p) { p[next()] += 1; }",
                          "int f(int x, int y) { x += _Generic(1, default: 0, int: y=2); return x; }",
                          "int f(int x, int y) { x += (y=2); return x; }",
                          "int f(int *p, int y) { p[0] += (y=2); return y; }",
                          "int f(int *p, int y) { p[y=0] += 2; return y; }",
                          "void f(int x) { _Generic(1, int: x) += 1; }",
                          "int f(int *p) { return *p += *p; }",
                          "int f(int *p) { return *(p += 1); }",
                          "int f(int *p) { return *p++ = 5; }",
                          "int f(int *p, int *q) { return *p = *q = 3; }"}) {
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && !tu->empty() && tu->back().definition, text);
  }
  {
    constexpr std::string_view text = "void f(const int *p) { *p += 1; }";
    reject(text, c23::IntReturnBodyProblem::unsupported_while_assignment_target, text.find("+="));
  }
  {
    constexpr std::string_view text = "int f(unsigned char *p) { return (*p) = 511; }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (tu && tu->size() == 1 && tu->front().definition) {
      const auto widen = in.ast.get<ast::ImplicitConversion>(returned_expression(in, *tu->front().definition));
      const auto store = in.ast.get<ast::ScalarAssign>(widen.operand.id);
      const auto narrow = in.ast.get<ast::ImplicitConversion>(store.rhs.id);
      const auto byte = ast::builtin(in, ast::Builtin::unsigned_char);
      check(narrow.info.type == byte && narrow.conversion == ast::ConversionKind::integral &&
            store.info.type == byte && store.info.category == ast::ValueCategory::prvalue &&
            widen.info.type == ast::builtin(in, ast::Builtin::int_) && widen.conversion == ast::ConversionKind::integral,
            "assignment narrows to the pointed-to byte before its value is converted for return");
    }
  }
  // N3096 §§6.5.2.4, 6.5.3.1 and 6.5.3.4. Both updates are
  // values in C, even when the operand is a grouped designator.
  for (const auto text : {"int f(int *p) { return *p++; }", "int f(int *p) { return ++*p; }",
                          "int f(int x, int y) { x += _Generic(y++, default: y=2, int: 1); return x; }",
                          "int f(int n) { return 3 * ++(n); }",
                          "int f(void) { short b=1; b++; return --b; }",
                          "int f(void) { bool b=true; return ++b; }",
                          "int f(unsigned char *p) { return p[0]++; }",
                          "int f(int *p) { ++*p; (*p)++; return *p; }",
                          "int next(void); void f(int *p) { ++p[next()]; }",
                          "int f(int *p, int i) { p[i++]++; return i; }",
                          "int g(int *, int); int f(void) { int n = 3; int m = 4; return g(&n, ++m); }"}) {
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && !tu->empty() && tu->back().definition, text);
  }
  {
    constexpr std::string_view text = "int f(int *p) { return (*p)++; }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (tu && tu->size() == 1 && tu->front().definition) {
      const auto result = returned_expression(in, *tu->front().definition);
      const auto update = in.ast.get<ast::Unary>(result);
      const auto group = in.ast.get<ast::Paren>(update.operand.id);
      const auto element = in.ast.get<ast::Unary>(group.operand.id);
      check(in.ast.width(result) == 5 && update.op == ast::UnaryOp::post_inc &&
            update.info.category == ast::ValueCategory::prvalue && update.operand.at == 0 &&
            group.info.category == ast::ValueCategory::lvalue && group.operand.at == 1 &&
            element.op == ast::UnaryOp::deref && element.info.category == ast::ValueCategory::lvalue,
            "postfix applies to the grouped pointee, preserving its lvalue until the update");
    }
  }
  for (const std::string_view text : {"int f(const int n) { return n++; }",
                                      "int f(int n) { return (n=1)++; }",
                                      "int f(int n) { return ++(n,n); }",
                                      "int f(int n) { return ++n++; }",
                                      "int f(const int *p) { return ++*p; }",
                                      "void f(int *p, const int *q) { p[q[0]++] = 1; }",
                                      "int f(void *p) { return sizeof(p++); }"})
    reject(text, c23::IntExpressionProblem::invalid_update_target, text.find("++"));
  for (const std::string_view text : {"int f(int n) { return (++n) = 3; }",
                                      "int f(int n) { return n++ = 3; }"})
    reject(text, c23::IntExpressionProblem::invalid_assignment_target, text.find('='));
  // N3096 §§6.3.2.3, 6.5.15. Compose the arms before converting
  // the return value. A (void *)0 constant differs from a void * object.
  {
    struct Arm {
      std::string_view expression;
      ast::u32 width;
      K conversion;
    };
    for (const auto& [other, width, conversion] : std::array{
             Arm{"p", 1, K::lvalue_to_rvalue}, Arm{"q", 1, K::qualification},
             Arm{"v", 1, K::qualification}, Arm{"(0UL)", 3, K::null_pointer},
             Arm{"nullptr", 1, K::null_pointer}, Arm{"(void *)0", 5, K::null_pointer},
             Arm{"(const void *)0", 6, K::null_pointer}, Arm{"(const void *)q", 6, K::pointer},
             Arm{"5UL - 5UL", 3, K::null_pointer}, Arm{"(void *)(5UL - 5UL)", 9, K::null_pointer}}) {
      for (const bool reverse : {false, true}) {
        // Only the unqualified void * cast of integer zero is a null
        // pointer constant. A qualified void pointer sets the common type.
        const bool erased = other == "v" || other.starts_with("(const void *)");
        const auto text = std::format(
            "const {} *pick(int n, const int *p, int *const q, void *v) {{ return n ? {} : {}; }}",
            erased ? "void" : "int", reverse ? other : "p", reverse ? "p" : other);
        const auto input = pp::preprocess(session, text, file);
        const auto tu = analyze(input.region);
        check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
        if (!tu || tu->size() != 1 || !tu->front().definition) continue;
        const auto& fn = *tu->front().definition;
        const auto root = returned_expression(in, fn);
        check(in.ast.is<ast::Conditional>(root), text);
        if (!in.ast.is<ast::Conditional>(root)) continue;
        const auto choice = in.ast.get<ast::Conditional>(root);
        const auto element = erased ? ast::Builtin::void_ : ast::Builtin::int_;
        const auto common = ast::pointer_to(in, ast::builtin(in, element, ast::Cv::const_));
        check(choice.info.type == common && choice.info.category == ast::ValueCategory::prvalue &&
              in.ast.width(root) == 4 + width && choice.condition.at == 0 && choice.then_.at == 2 &&
              choice.else_.at == (reverse ? 3 + width : 4) &&
              input.region.site(fn.begin + 2 + choice.else_.at).offset == text.find(": ") + 2, text);
        const auto first = reverse ? choice.else_ : choice.then_;
        const auto second = reverse ? choice.then_ : choice.else_;
        check(in.ast.is<ast::ImplicitConversion>(first.id) && in.ast.is<ast::ImplicitConversion>(second.id), text);
        if (!in.ast.is<ast::ImplicitConversion>(first.id) || !in.ast.is<ast::ImplicitConversion>(second.id)) continue;
        const auto a = in.ast.get<ast::ImplicitConversion>(first.id);
        const auto b = in.ast.get<ast::ImplicitConversion>(second.id);
        check(a.info.type == common && a.conversion == (erased ? K::pointer : K::lvalue_to_rvalue) &&
              b.info.type == common && b.conversion == conversion && in.ast.width(second.id) == width, text);
      }
    }
  }
  for (const std::string_view text : {"int *f(int n, int *p, int *q) { return (n ? p : q) = p; }",
                                      "int f(int n, int *p, const int *q) { return *(n ? p : q) = 1; }"})
    reject(text, c23::IntExpressionProblem::invalid_assignment_target, text.find('='));
  // N3096 §6.5.8, N3220 §6.5.9. The common pointer type keeps
  // pointee qualifiers. Only the C predicate result converts to int.
  for (const auto& [op, kind] : std::array{
           std::pair{"<", ast::BinaryOp::lt}, std::pair{"<=", ast::BinaryOp::le},
           std::pair{">", ast::BinaryOp::gt}, std::pair{">=", ast::BinaryOp::ge}}) {
    for (const bool reverse : {false, true}) {
      const auto text = std::format("int order(int *const a, const int *b) {{ return {} {} {}; }}",
                                    reverse ? "b" : "a", op, reverse ? "a" : "b");
      const auto input = pp::preprocess(session, text, file);
      const auto tu = analyze(input.region);
      check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
      if (!tu || tu->size() != 1 || !tu->front().definition) continue;
      const auto& fn = *tu->front().definition;
      const auto result = in.ast.get<ast::ImplicitConversion>(returned_expression(in, fn));
      const auto cmp = in.ast.get<ast::Binary>(result.operand.id);
      const auto qualify = in.ast.get<ast::ImplicitConversion>((reverse ? cmp.rhs : cmp.lhs).id);
      const auto a = in.ast.get<ast::ImplicitConversion>(qualify.operand.id);
      const auto b = in.ast.get<ast::ImplicitConversion>((reverse ? cmp.lhs : cmp.rhs).id);
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      const auto common = ast::pointer_to(in, ast::with_cv(integer, ast::Cv::const_));
      const auto first = fn.begin + 2;
      check(result.conversion == ast::ConversionKind::integral && result.info.type == integer &&
            result.info.category == ast::ValueCategory::prvalue && cmp.op == kind &&
            cmp.info.type == ast::builtin(in, ast::Builtin::bool_) && in.ast.width(result.operand.id) == 3 &&
            cmp.lhs.at == 0 && cmp.rhs.at == 2 && input.region.site(first + 1).offset == text.find(op) &&
            input.region.site(first + cmp.lhs.at).offset == text.find("return ") + 7 &&
            input.region.site(first + cmp.rhs.at).offset == text.find(';') - 1, text);
      check(qualify.conversion == ast::ConversionKind::qualification && qualify.info.type == common &&
            a.conversion == ast::ConversionKind::lvalue_to_rvalue && a.info.type == ast::pointer_to(in, integer) &&
            b.conversion == ast::ConversionKind::lvalue_to_rvalue && b.info.type == common &&
            in.ast.get<ast::LocalRef>(a.operand.id).local == 0 && in.ast.get<ast::LocalRef>(b.operand.id).local == 1,
            text);
    }
  }
  for (const auto text : {"int f(void *a, const void *b) { return a <= b; }",
                          "int f(const void *a, void *b) { return a > b; }",
                          "int f(const int *a, void *b) { return a == b; }",
                          "int f(int *a) { return _Generic(a >= a, int: 1); }",
                          "int f(void) { int a[2]; return a < a + 2 && &a[1] <= &a[2]; }"}) {
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
  }
  for (const std::string_view text : {"int f(int *a, unsigned int *b) { return a < b; }",
                                      "int f(char *a, int *b) { return a >= b; }",
                                      "int f(void *a, const int *b) { return a <= b; }",
                                      "int f(int *a, void *b) { return a > b; }",
                                      "int f(int *a) { return a < 0; }",
                                      "int take(int); int f(int *p) { return take(p < 0); }",
                                      "int take(int); int f(int *p) { return take(take(p <= 0)); }",
                                      "int f(int *a) { return (0UL) >= a; }",
                                      "int f(int *a) { return a > (void *)0; }",
                                      "int f(int *a, int n) { return n <= a + 1; }",
                                      "int f(int *a, int *b) { return a < b < a; }"})
    reject(text, c23::IntExpressionProblem::invalid_pointer_order, text.find_last_of("<>"));

  // N3096 §§6.3.2.3, 6.4.4.5 and C++ [lex.nullptr]. The shared constant
  // belongs to the literal, independently of the destination pointer.
  sema::Types types(in, target);
  sema::Values values(in, types);
  const auto nullptr_type = ast::builtin(in, B::nullptr_t);
  const auto nullptr_value = values.null_pointer(nullptr_type);

  // N3096 §§6.3.1.2, 6.5.3.3, 6.5.13–15, 6.8.4–5. Preserve
  // nullptr_t until the truth conversion. Logical results have C type int.
  {
    const auto boolean = ast::builtin(in, B::bool_);
    const auto integer = ast::builtin(in, B::int_);
    const auto null_test = [&](ast::NodeId id) {
      if (!in.ast.is<ast::ImplicitConversion>(id)) return false;
      const auto test = in.ast.get<ast::ImplicitConversion>(id);
      return test.conversion == K::boolean && test.info.type == boolean &&
             test.info.category == ast::ValueCategory::prvalue && test.operand.at == 0 && in.ast.width(id) == 1 &&
             in.ast.is<ast::Literal>(test.operand.id) && in.ast.get<ast::Literal>(test.operand.id).value == nullptr_value &&
             in.ast.get<ast::Literal>(test.operand.id).info.type == nullptr_type;
    };
    constexpr std::string_view control =
        "int f(void) { if (nullptr) return 1; while (nullptr) break; "
        "do {} while (nullptr); for (; nullptr; ) break; return nullptr ? 2 : 3; }";
    const auto input = pp::preprocess(session, control, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, control);
    if (tu && tu->size() == 1 && tu->front().definition) {
      const auto& fn = *tu->front().definition;
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      check(stmts.size() == 5, control);
      if (stmts.size() == 5) {
        const std::array tests{in.ast.get<ast::If>(stmts[0].id).condition,
                               in.ast.get<ast::While>(stmts[1].id).condition,
                               in.ast.get<ast::Do>(stmts[2].id).condition,
                               in.ast.get<ast::For>(stmts[3].id).condition};
        for (std::size_t i = 0; i < tests.size(); ++i) {
          const auto site = fn.begin + stmts[i].at + tests[i].at;
          check(null_test(tests[i].id) && input.region.spelling(input.region.tokens[site]) == "nullptr",
                "each statement tests the original null literal at its own source position");
        }
        const auto branch = in.ast.get<ast::Conditional>(returned_expression(in, fn));
        check(branch.info.type == integer && branch.condition.at == 0 && null_test(branch.condition.id) &&
              branch.then_.at == 2 && branch.else_.at == 4, "convert only the controlling operand to bool");
      }
    }

    for (const std::string_view expr : {"!nullptr", "nullptr && tick()", "tick() && nullptr",
                                        "nullptr || tick()", "tick() || nullptr"}) {
      const auto text = std::format("int tick(void); int f(void) {{ return {}; }}", expr);
      const auto source = pp::preprocess(session, text, file);
      const auto result = analyze(source.region);
      check(source.diags.empty() && result && result->size() == 2 && result->back().definition, text);
      if (!result || result->size() != 2 || !result->back().definition) continue;
      const auto id = returned_expression(in, *result->back().definition);
      check(in.ast.is<ast::ImplicitConversion>(id), text);
      if (!in.ast.is<ast::ImplicitConversion>(id)) continue;
      const auto predicate = in.ast.get<ast::ImplicitConversion>(id);
      check(predicate.conversion == K::integral && predicate.info.type == integer &&
            predicate.info.category == ast::ValueCategory::prvalue && predicate.operand.at == 0, text);
      if (expr.front() == '!') {
        const auto negated = in.ast.get<ast::Unary>(predicate.operand.id);
        check(negated.op == ast::UnaryOp::not_ && negated.info.type == boolean &&
              negated.operand.at == 1 && null_test(negated.operand.id), text);
      } else {
        const auto op = in.ast.get<ast::OrderedBinary>(predicate.operand.id);
        const bool first = expr.starts_with("nullptr");
        const auto call = in.ast.get<ast::ImplicitConversion>((first ? op.rhs : op.lhs).id);
        check(op.op == (expr.contains("&&") ? ast::OrderedOp::logical_and : ast::OrderedOp::logical_or) &&
              op.info.type == boolean && op.lhs.at == 0 && op.rhs.at == (first ? 2u : 4u) &&
              null_test((first ? op.lhs : op.rhs).id) && call.conversion == K::boolean &&
              in.ast.is<ast::Call>(call.operand.id) &&
              in.ast.get<ast::Call>(call.operand.id).function == result->front().declaration.entity, text);
      }
    }
  }
  for (const std::string_view text : {"void f(void) { switch (nullptr) {} }",
                                      "int f(void) { return +nullptr; }"})
    reject(text, c23::IntExpressionProblem::unsupported_literal_type, text.find("nullptr"));
  for (const std::string_view text : {"int f(void) { return nullptr + 1; }",
                                      "int f(void) { return 1 * nullptr; }"})
    reject(text, c23::IntExpressionProblem::unsupported_infix_operator, text.find_first_of("+*"));

  // N3096 §§6.3.1.2, 6.5.2.2, 6.5.4, 6.5.16.1, 6.7.10 and 6.8.6.4.
  // Each context must test the original pointer at its full width.
  for (const auto& [operand, kind] : std::array{
           std::pair{"p", B::int_}, std::pair{"v", B::void_}, std::pair{"nullptr", B::nullptr_t}}) {
    const auto text = std::format(
        "void take(_Bool); bool f(const int *const p, const void *v) {{ "
        "const bool first = {0}; bool flag = (_Bool){0}; flag = {0}; take({0}); return {0}; }}", operand);
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (!tu || tu->size() != 2 || !tu->back().definition) continue;
    const auto& fn = *tu->back().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    const auto boolean = ast::builtin(in, B::bool_);
    check(slots.size() == 4 && slots[2].type == ast::with_cv(boolean, ast::Cv::const_) &&
          slots[3].type == boolean && stmts.size() == 5, text);
    if (slots.size() != 4 || stmts.size() != 5) continue;
    const auto truth = [&](ast::NodeId id, ast::u32 prefix = 0) {
      check(in.ast.is<ast::ImplicitConversion>(id), text);
      if (!in.ast.is<ast::ImplicitConversion>(id)) return;
      const auto test = in.ast.get<ast::ImplicitConversion>(id);
      check(test.conversion == K::boolean && test.info.type == boolean &&
            test.info.category == ast::ValueCategory::prvalue && test.operand.at == prefix &&
            in.ast.width(id) == prefix + 1, text);
      if (kind == B::nullptr_t) {
        check(in.ast.is<ast::Literal>(test.operand.id) &&
              in.ast.get<ast::Literal>(test.operand.id).value == nullptr_value &&
              in.ast.get<ast::Literal>(test.operand.id).info.type == nullptr_type, text);
      } else {
        const auto read = in.ast.get<ast::ImplicitConversion>(test.operand.id);
        check(read.conversion == K::lvalue_to_rvalue &&
              read.info.type == ast::pointer_to(in, ast::builtin(in, kind, ast::Cv::const_)) &&
              in.ast.get<ast::LocalRef>(read.operand.id).local == (kind == B::int_ ? 0u : 1u), text);
      }
    };
    truth(in.ast.get<ast::LocalVar>(slots[2].decl).init.id);
    truth(in.ast.get<ast::LocalVar>(slots[3].decl).init.id, 3);
    const auto assignment = in.ast.get<ast::ExprStmt>(stmts[2].id).expr;
    const auto discard = in.ast.get<ast::ImplicitConversion>(assignment.id);
    const auto store = in.ast.get<ast::ScalarAssign>(discard.operand.id);
    check(discard.conversion == K::to_void && store.info.type == boolean && store.rhs.at == 2, text);
    truth(store.rhs.id);
    const auto call = in.ast.get<ast::Call>(in.ast.get<ast::ExprStmt>(stmts[3].id).expr.id);
    const auto args = in.ast.children(call.args);
    check(call.function == tu->front().declaration.entity && args.size() == 1 && args.front().at == 2, text);
    if (args.size() == 1) truth(args.front().id);
    truth(returned_expression(in, fn));
  }
  {
    constexpr std::string_view text = "bool f(int n, int *p, int *q) { return n ? p++ : q++; }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (tu && tu->size() == 1 && tu->front().definition) {
      const auto result = in.ast.get<ast::ImplicitConversion>(returned_expression(in, *tu->front().definition));
      const auto choice = in.ast.get<ast::Conditional>(result.operand.id);
      check(result.conversion == K::boolean && choice.info.type == ast::pointer_to(in, ast::builtin(in, B::int_)) &&
            in.ast.get<ast::Unary>(choice.then_.id).op == ast::UnaryOp::post_inc &&
            in.ast.get<ast::Unary>(choice.else_.id).op == ast::UnaryOp::post_inc,
            "keep each pointer update in its selected arm before testing the result");
    }
  }
  // N3096 §6.5.16.2/1 requires the pointer on the left of +=.
  // GCC and Clang also accept bool on the left as the integer offset,
  // converting the resulting pointer back to bool (#4176).
  for (const std::string_view text : {
           "bool f(bool b, const int *const p) { return b += p; }",
           "bool f(bool *flags, const int *const p, int i) { return flags[i++] += p; }"}) {
    reject(text, c23::IntExpressionProblem::invalid_boolean_pointer_compound, text.find("+="));
    for (const auto mode : {ast::Compatibility::gcc, ast::Compatibility::clang}) {
      auto peer_config = config;
      peer_config.compatibility = mode;
      pp::Session peer_session(host, peer_config);
      const auto input = pp::preprocess(peer_session, text, file);
      const auto tu = c23::analyze_translation_unit(in, target, mode, ast::seed(file), item, input.region, &arena)
                          .transform(function_declarations);
      check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
      if (!tu || tu->size() != 1 || !tu->front().definition) continue;
      const auto& fn = *tu->front().definition;
      const auto root = returned_expression(in, fn);
      check(in.ast.is<ast::ScalarAssign>(root), text);
      if (!in.ast.is<ast::ScalarAssign>(root)) continue;
      const auto store = in.ast.get<ast::ScalarAssign>(root);
      const auto pointer = ast::pointer_to(in, ast::builtin(in, B::int_, ast::Cv::const_));
      const auto boolean = ast::builtin(in, B::bool_);
      const auto read = in.ast.get<ast::ImplicitConversion>(store.rhs.id);
      check(store.op == ast::AssignOp::add && store.computation == pointer && store.info.type == boolean &&
            store.info.category == ast::ValueCategory::prvalue && store.lhs.at == 0 &&
            read.conversion == K::lvalue_to_rvalue && read.info.type == pointer &&
            in.ast.get<ast::LocalRef>(read.operand.id).local == 1 &&
            input.region.site(fn.begin + 2 + store.rhs.at).offset == text.rfind('p'), text);
      if (text.contains("flags")) {
        const auto element = in.ast.get<ast::Unary>(store.lhs.id);
        const auto address = in.ast.get<ast::Binary>(element.operand.id);
        check(element.op == ast::UnaryOp::deref && element.info.type == boolean &&
              element.info.category == ast::ValueCategory::lvalue && address.op == ast::BinaryOp::add &&
              in.ast.get<ast::Unary>(address.rhs.id).op == ast::UnaryOp::post_inc && store.rhs.at == 6,
              "the indexed compound assignment retains a single post-increment in its destination");
      } else {
        check(in.ast.get<ast::LocalRef>(store.lhs.id).local == 0 && store.rhs.at == 2, text);
      }
    }
  }
  for (const std::string_view text : {"int f(int *p) { int n = 0; return n = p; }",
                                      "int f(int *p) { int n = 0; return n += p; }",
                                      "int f(void *p) { bool b = false; return b += p; }",
                                      "int f(int *p) { bool b = false; return b -= p; }"})
    reject(text, c23::IntExpressionProblem::unsupported_identifier_operand, text.rfind('p'));

  // N3096 §§6.3.2.3 and 6.5.9. Preserve the source order and convert
  // just the null operand to the other operand's exact pointer type.
  for (const bool left : {false, true}) {
    for (const bool keyword : {false, true}) {
      const auto null = keyword ? "(nullptr)" : "(0UL)";
      const auto text = std::format("int test(const int *p) {{ return {} {} {}; }}",
                                    left ? null : "p", keyword ? "==" : "!=", left ? "p" : null);
      const auto input = pp::preprocess(session, text, file);
      const auto tu = analyze(input.region);
      check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
      if (!tu || tu->size() != 1 || !tu->front().definition) continue;
      const auto result = in.ast.get<ast::ImplicitConversion>(returned_expression(in, *tu->front().definition));
      const auto cmp = in.ast.get<ast::Binary>(result.operand.id);
      const auto read = in.ast.get<ast::ImplicitConversion>((left ? cmp.rhs : cmp.lhs).id);
      const auto arg = left ? cmp.lhs : cmp.rhs;
      const auto convert = in.ast.get<ast::ImplicitConversion>(arg.id);
      const auto grouped = in.ast.get<ast::Paren>(convert.operand.id);
      const auto literal = in.ast.get<ast::Literal>(grouped.operand.id);
      const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_, ast::Cv::const_));
      check(result.conversion == ast::ConversionKind::integral &&
            result.info.type == ast::builtin(in, ast::Builtin::int_) &&
            cmp.info.type == ast::builtin(in, ast::Builtin::bool_) &&
            cmp.op == (keyword ? ast::BinaryOp::eq : ast::BinaryOp::ne) &&
            cmp.lhs.at == 0 && cmp.rhs.at == (left ? 4u : 2u) && in.ast.width(result.operand.id) == 5 &&
            read.conversion == ast::ConversionKind::lvalue_to_rvalue && read.info.type == pointer &&
            in.ast.get<ast::LocalRef>(read.operand.id).local == 0 &&
            convert.conversion == ast::ConversionKind::null_pointer && convert.info.type == pointer &&
            in.ast.width(arg.id) == 3 && convert.operand.at == 0 && grouped.operand.at == 1 &&
            literal.info.type == (keyword ? nullptr_type : ast::builtin(in, B::unsigned_long)) &&
            literal.value == (keyword ? nullptr_value : ast::int_value(in, target, B::unsigned_long, 0)),
            text);
    }
  }
  for (const auto& [formal, element] : std::array{
           std::pair{"const void *", ast::builtin(in, ast::Builtin::void_, ast::Cv::const_)},
           std::pair{"volatile short *", ast::builtin(in, ast::Builtin::short_, ast::Cv::volatile_)}}) {
    const auto text = std::format(
        "int inspect({}); int f(void) {{ return inspect((nullptr)) + inspect((0)); }}", formal);
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (tu && tu->size() == 2 && tu->back().definition) {
      const auto sum = in.ast.get<ast::Binary>(returned_expression(in, *tu->back().definition));
      for (const auto child : {sum.lhs, sum.rhs}) {
        const auto call = in.ast.get<ast::Call>(child.id);
        const auto args = in.ast.children(call.args);
        check(call.function == tu->front().declaration.entity && args.size() == 1 &&
              args[0].at == 2 && in.ast.width(args[0].id) == 3, text);
        if (args.size() != 1) continue;
        const auto conversion = in.ast.get<ast::ImplicitConversion>(args[0].id);
        const auto group = in.ast.get<ast::Paren>(conversion.operand.id);
        const auto literal = in.ast.get<ast::Literal>(group.operand.id);
        const bool keyword = child.at == sum.lhs.at;
        const auto site = tu->back().definition->begin + 2 + child.at + args[0].at + group.operand.at;
        check(conversion.conversion == K::null_pointer && conversion.info.type == ast::pointer_to(in, element) &&
              conversion.operand.at == 0 && group.operand.at == 1 && in.ast.width(group.operand.id) == 1 &&
              literal.info.category == ast::ValueCategory::prvalue &&
              literal.info.type == (keyword ? nullptr_type : ast::builtin(in, B::int_)) &&
              literal.value == (keyword ? nullptr_value : ast::int_value(in, target, B::int_, 0)) &&
              input.region.site(site).offset == text.find(keyword ? "nullptr" : "0"), text);
      }
    }
  }
  // N3096 §§6.3.2.3/3, 6.6. Proving zero must preserve the written
  // integer computation beneath each null pointer conversion.
  {
    constexpr std::string_view text =
        "int inspect(const int *); int f(void) { const int *p = 5UL - 5UL; "
        "p = 5UL - 5UL; inspect(5UL - 5UL); inspect((void *)(5UL - 5UL)); return 5UL - 5UL == p; }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (tu && tu->size() == 2 && tu->back().definition) {
      const auto& fn = *tu->back().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      const auto pointer = ast::pointer_to(in, ast::builtin(in, B::int_, ast::Cv::const_));
      const auto argument = [&](unsigned i) {
        const auto call = in.ast.get<ast::Call>(in.ast.get<ast::ExprStmt>(stmts[i].id).expr.id);
        const auto args = in.ast.children(call.args);
        check(call.function == tu->front().declaration.entity && args.size() == 1 && args[0].at == 2, text);
        return args.empty() ? ast::NodeId::none : args[0].id;
      };
      check(slots.size() == 1 && stmts.size() == 5, text);
      if (slots.size() == 1 && stmts.size() == 5) {
        const auto init = in.ast.get<ast::LocalVar>(slots[0].decl).init.id;
        const auto discard = in.ast.get<ast::ImplicitConversion>(in.ast.get<ast::ExprStmt>(stmts[1].id).expr.id);
        const auto store = in.ast.get<ast::ScalarAssign>(discard.operand.id);
        const auto pred = in.ast.get<ast::ImplicitConversion>(returned_expression(in, fn));
        const auto cmp = in.ast.get<ast::Binary>(pred.operand.id);
        const auto null = in.ast.get<ast::ImplicitConversion>(init);
        const auto diff = in.ast.get<ast::Binary>(null.operand.id);
        check(null.conversion == K::null_pointer && null.info.type == pointer && null.operand.at == 0 &&
              in.ast.width(init) == 3 && diff.op == ast::BinaryOp::sub && diff.rhs.at == 2 &&
              diff.info.type == ast::builtin(in, B::unsigned_long) && cmp.op == ast::BinaryOp::eq &&
              cmp.rhs.at == 4 && init == store.rhs.id && init == argument(2) && init == cmp.lhs.id, text);
        const auto outer = in.ast.get<ast::ImplicitConversion>(argument(3));
        const auto cast = in.ast.get<ast::ImplicitConversion>(outer.operand.id);
        check(outer.conversion == K::null_pointer && outer.info.type == pointer && outer.operand.at == 0 &&
              in.ast.width(outer.operand.id) == 9 && cast.conversion == K::null_pointer &&
              cast.info.type == ast::pointer_to(in, ast::builtin(in, B::void_)) && cast.operand.at == 4 &&
              in.ast.get<ast::Paren>(cast.operand.id).operand.id == null.operand.id, text);
      }
    }
  }
  for (const auto zero : {"false", "'\\0'", "-0", "(unsigned char)256", "sizeof(int) - sizeof(int)",
                          "0 && (1 / 0)", "1 ? 0 : (1 / 0)", "0 ? 1, 2 : 0"}) {
    const auto text = std::format("int *f(void) {{ return {}; }}", zero);
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (!tu || tu->size() != 1 || !tu->front().definition) continue;
    const auto result = in.ast.get<ast::ImplicitConversion>(returned_expression(in, *tu->front().definition));
    check(result.conversion == K::null_pointer && result.info.type == ast::pointer_to(in, ast::builtin(in, B::int_)),
          text);
  }
  for (const auto expr : {"n - n", "0 * n", "(1, 0)", "(n = 0)", "1 + 1", "1 / 0"}) {
    const auto text = std::format("int *f(int n) {{ return {}; }}", expr);
    reject(text, c23::IntExpressionProblem::unsupported_pointer_assignment, text.find(expr));
  }
  {
    constexpr std::string_view text = "int inspect(int *); int f(int n) { return inspect(n - n); }";
    reject(text, pointer_argument_requires_address, text.find("n - n"));
    constexpr std::string_view choice = "int *choose(int pick, int *p, int n) {\n    return pick ? p : n - n;\n}";
    reject(choice, c23::IntExpressionProblem::invalid_pointer_conditional, choice.find('?'));
  }
  // N3096 §§6.3.2.3 and 6.5.4. The explicit cast can remove a pointee
  // qualifier. Reading the pointer itself only removes top-level const.
  for (const bool qualified : {false, true}) {
    const auto text = std::format(
        "int inspect({0}void *); int f(const int *const p) {{ return inspect(({0}void *)p); }}",
        qualified ? "const " : "");
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (!tu || tu->size() != 2 || !tu->back().definition) continue;
    const auto& fn = *tu->back().definition;
    const auto call = in.ast.get<ast::Call>(returned_expression(in, fn));
    const auto args = in.ast.children(call.args);
    check(args.size() == 1 && args.front().at == 2, text);
    if (args.size() != 1) continue;
    const auto cast = in.ast.get<ast::ImplicitConversion>(args.front().id);
    const auto read = in.ast.get<ast::ImplicitConversion>(cast.operand.id);
    const auto ref = in.ast.get<ast::LocalRef>(read.operand.id);
    const auto prefix = qualified ? 5u : 4u;
    const auto pointee = ast::builtin(in, B::void_, qualified ? ast::Cv::const_ : ast::Cv::none);
    const auto target_type = ast::pointer_to(in, pointee);
    const auto source_type = ast::pointer_to(in, ast::builtin(in, B::int_, ast::Cv::const_));
    check(cast.conversion == K::pointer && cast.info.type == target_type &&
          cast.info.category == ast::ValueCategory::prvalue && cast.operand.at == prefix &&
          in.ast.width(args.front().id) == prefix + 1 && in.ast.width(cast.operand.id) == 1 &&
          input.region.site(fn.begin + 2 + args.front().at + cast.operand.at).offset == text.rfind("p)"), text);
    check(read.conversion == K::lvalue_to_rvalue && read.info.type == source_type && read.operand.at == 0 &&
          ref.info.type == ast::with_cv(source_type, ast::Cv::const_) && ref.local == 0, text);
  }
  for (const std::string_view text : {"void f(int *p, int *q) { p = (const void *)q; }",
                                      "void f(int *p) { p = (const void *)0; }"})
    reject(text, c23::IntExpressionProblem::unsupported_pointer_assignment, text.find("(const void"));
  for (const std::string_view text : {"int inspect(int *); int f(int *q) { return inspect((const void *)q); }",
                                      "int inspect(int *); int f(void) { return inspect((const void *)0); }"})
    reject(text, c23::DirectIntCallProblem::discarded_pointer_qualifiers, text.find("(const void"));
  // N3096 §§6.3.2.3, 6.5.4, 6.5.9, 6.5.16.1 and 6.7.10.
  // An explicit void-pointer cast is part of the written null constant.
  // Retain both conversions and the grouping at every use site.
  for (const auto expr : {"inspect(((void *)0))", "p == ((void *)0)", "((void *)0) != p",
                          "inspect(p = ((void *)0))"}) {
    const auto text = std::format("int inspect(const int *); int f(void) {{ "
                                  "const int *p = 0U; p = nullptr; return {}; }}", expr);
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (!tu || tu->size() != 2 || !tu->back().definition) continue;
    const auto& fn = *tu->back().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_, ast::Cv::const_));
    check(slots.size() == 1 && slots[0].type == pointer && stmts.size() == 3, text);
    if (slots.size() != 1 || stmts.size() != 3) continue;
    const auto local = in.ast.get<ast::LocalVar>(slots.front().decl);
    const auto init = in.ast.get<ast::ImplicitConversion>(local.init.id);
    const auto statement = in.ast.get<ast::ExprStmt>(stmts[1].id);
    const auto discard = in.ast.get<ast::ImplicitConversion>(statement.expr.id);
    const auto stored = [&](ast::NodeId id) {
      const auto store = in.ast.get<ast::ScalarAssign>(id);
      check(store.info.type == pointer && store.info.category == ast::ValueCategory::prvalue &&
            store.lhs.at == 0 && store.rhs.at == 2 && in.ast.get<ast::LocalRef>(store.lhs.id).local == 0, text);
      return store.rhs.id;
    };
    const auto value = in.ast.get<ast::ImplicitConversion>(stored(discard.operand.id));
    check(local.init.at == 5 && init.info.type == pointer && init.conversion == ast::ConversionKind::null_pointer &&
          in.ast.get<ast::Literal>(init.operand.id).info.type == ast::builtin(in, ast::Builtin::unsigned_int) &&
          discard.conversion == ast::ConversionKind::to_void && value.info.type == pointer &&
          value.conversion == ast::ConversionKind::null_pointer &&
          in.ast.get<ast::Literal>(value.operand.id).value == nullptr_value, text);
    const auto result = returned_expression(in, fn);
    ast::NodeId converted;
    if (in.ast.is<ast::Call>(result)) {
      const auto args = in.ast.children(in.ast.get<ast::Call>(result).args);
      check(args.size() == 1 && args[0].at == 2, text);
      if (args.size() != 1) continue;
      converted = text.contains("inspect(p =") ? stored(args[0].id) : args[0].id;
    } else {
      const auto cmp = in.ast.get<ast::Binary>(in.ast.get<ast::ImplicitConversion>(result).operand.id);
      const bool left = cmp.op == ast::BinaryOp::ne;
      check(cmp.rhs.at == (left ? 8u : 2u), text);
      converted = left ? cmp.lhs.id : cmp.rhs.id;
    }
    const auto outer = in.ast.get<ast::ImplicitConversion>(converted);
    const auto group = in.ast.get<ast::Paren>(outer.operand.id);
    const auto cast = in.ast.get<ast::ImplicitConversion>(group.operand.id);
    check(outer.info.type == pointer && outer.conversion == ast::ConversionKind::null_pointer &&
          outer.operand.at == 0 && in.ast.width(converted) == 7 && group.operand.at == 1 &&
          cast.info.type == ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_)) &&
          cast.conversion == ast::ConversionKind::null_pointer && in.ast.width(group.operand.id) == 5 &&
          cast.operand.at == 4 && in.ast.get<ast::Literal>(cast.operand.id).info.type == ast::builtin(in, ast::Builtin::int_),
          text);
  }
  {
    constexpr std::string_view text = "int inspect(int *); int f(void) { return inspect(((void *)1)); }";
    reject(text, nonzero_pointer_argument, text.find('1'));
    constexpr std::string_view variable = "int inspect(int *); int f(int n) { return inspect(((void *)n)); }";
    reject(variable, unsupported_argument, variable.rfind('n'));
    constexpr std::string_view zero = "int inspect(int *); int f(void) { int n = 0; return inspect((n)); }";
    reject(zero, pointer_argument_requires_address, zero.find("(n)"));
  }
  for (const auto text : {"int f(int *q) { const int *p = nullptr; p = q; return p == q; }",
                          "int f(void) { void *p = ((void *)0); p = nullptr; return 0 == p; }",
                          "int f(const int *q) { int *p = (void *)q; p = (void *)q; return p == q; }",
                          "int f(int *q) { const void *p = (const void *)q; return p == q; }",
                          "int f(void) { int *const p = nullptr; return p == 0; }",
                          "int f(int *p) { while (0) p = 0; return 1; }"}) {
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
  }
  for (const std::string_view text : {"void f(int *p) { p = (1U); }",
                                      "int f(int *p) { return (p = 1) == 0; }"})
    reject(text, c23::IntExpressionProblem::nonzero_pointer_assignment, text.find('1'));
  for (const std::string_view text : {"void f(int *p, const int *q) { p = q; }",
                                      "void f(int *p, char *q) { p = q; }",
                                      "void f(int *p) { int q = 0; p = q; }"})
    reject(text, c23::IntExpressionProblem::unsupported_pointer_assignment, text.rfind('q'));
  {
    constexpr std::string_view cast = "void f(int *p) { p = ((void *)1); }";
    reject(cast, c23::IntExpressionProblem::nonzero_null_pointer_cast, cast.find('1'));
    constexpr std::string_view frozen = "int f(int *const p) { return (p = nullptr) == 0; }";
    reject(frozen, c23::IntExpressionProblem::invalid_assignment_target, frozen.find('='));
  }
  // Null conversion needs no pointee access. The wider set of formals
  // does not yet admit general pointer arguments, even from void *.
  for (const std::string_view text : {
           "int inspect(volatile short *); int f(void *p) { return inspect(p); }",
           "int inspect(volatile short *); int f(void) { int n=1; return inspect(&n); }"})
    reject(text, unsupported_prototype, text.rfind("inspect"));
  for (const std::string_view text : {"int f(int *p) { return p == (1U); }",
                                      "int f(int *p) { return 1 != p; }"})
    reject(text, c23::IntExpressionProblem::invalid_pointer_equality_operand, text.find('1'));
  {
    constexpr std::string_view computed = "int check(int *p) {\n    return p == 2 * 3 - 5;\n}";
    reject(computed, c23::IntExpressionProblem::invalid_pointer_equality_operand, computed.find('2'));
  }
  for (const std::string_view text : {"int f(int *p, int n) { return p == n; }",
                                      "int f(int *p, int n) { return n != p; }"})
    reject(text, c23::IntExpressionProblem::invalid_pointer_equality_operand, text.rfind('n'));
  for (const std::string_view text : {"int f(int *p, int n) { return p == 0+n; }",
                                      "int f(int *p, int n) { return 0+n != p; }"})
    reject(text, c23::IntExpressionProblem::invalid_pointer_equality_operand, text.find('0'));
  {
    constexpr std::string_view text = "int f(void) { return nullptr; }";
    reject(text, c23::IntExpressionProblem::unsupported_literal_type, text.find("nullptr"));
  }
  for (const std::string_view text : {"int f(int n) { return &(n=2) != 0; }",
                                      "int f(int n) { return &(n,n) != 0; }",
                                      "int f(int n) { return &(n+1) != 0; }"})
    reject(text, c23::IntExpressionProblem::unsupported_address_operand, text.find('&') + 1);
  for (const std::string_view text : {
           "int f(int x) { return _Generic(1, default: x, int: x+1)=2; }",
           "int f(int x) { return (x=1)=2; }",
           "int f(const int x) { return x=1; }",
           "int f(const int *p) { return p[0]=1; }",
           "int f(const int *p) { return *p=1; }",
           "int g(int); int f(const int *p) { return g(*p=2); }",
           "int f(const unsigned char *p) { return (*p)=1; }",
           "int f(int *p) { return (*p=1)=2; }",
           "int f(int x) { return (x+=1)=2; }",
           "int f(int x) { return (x<<=1)=2; }",
           "int f(int x) { return (x, x)=1; }",
           "int f(int x) { return sizeof((x+1)=2); }"}) {
    reject(text, c23::IntExpressionProblem::invalid_assignment_target, text.rfind('='));
  }
  // N3096 §§6.5.1, 6.5.2.2 and 6.10.4. The identifier is not
  // followed by an opening parenthesis until after its designator closes.
  {
    constexpr std::string_view text =
        "int increment(int); void record(int);\n"
        "#define increment(x) missing(x)\n"
        "int run(int n) { (record)(((increment))(n)); return ((increment))((increment)(n)); }\n"
        "unsigned long width(int n) { return sizeof (increment)(n++); }\n";
    const auto tokens = pp::preprocess(session, text, file);
    const auto functions = analyze(tokens.region);
    check(tokens.diags.empty() && functions && functions->size() == 4 &&
          (*functions)[2].definition && (*functions)[3].definition, text);
    if (functions && functions->size() == 4 && (*functions)[2].definition && (*functions)[3].definition) {
      const auto& fn = *(*functions)[2].definition;
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      check(stmts.size() == 2 && in.ast.is<ast::ExprStmt>(stmts.front().id), text);
      if (stmts.size() == 2 && in.ast.is<ast::ExprStmt>(stmts.front().id)) {
        const auto increment = functions->front().declaration.entity;
        const auto effect = in.ast.get<ast::ExprStmt>(stmts.front().id).expr;
        const auto record = in.ast.get<ast::Call>(effect.id);
        const auto inputs = in.ast.children(record.args);
        check(record.function == (*functions)[1].declaration.entity && ast::is_void(in, record.info.type) &&
              inputs.size() == 1 && inputs[0].at == 4 && in.ast.get<ast::Call>(inputs[0].id).function == increment &&
              tokens.region.site(fn.begin + stmts[0].at + effect.at + inputs[0].at).offset ==
                  text.find("((increment))"), text);
        const auto parent = in.ast.get<ast::Call>(returned_expression(in, fn));
        const auto args = in.ast.children(parent.args);
        check(parent.function == increment && args.size() == 1 && args[0].at == 6 &&
              in.ast.get<ast::Call>(args[0].id).function == increment &&
              tokens.region.site(fn.begin + stmts[1].at + 1 + args[0].at).offset == text.rfind("(increment)(n)"), text);
      }
      const auto size = returned_expression(in, *(*functions)[3].definition);
      check(in.ast.is<ast::Literal>(size) && in.ast.get<ast::Literal>(size).value ==
            ast::int_value(in, target, target.size_type, 4), "a grouped call in sizeof contributes no runtime argument");
    }
  }
  for (const std::string_view code : {"int step(int); int f(int step) { return ((step))(1); }",
                                      "int step(int); void f(void) { int step = 0; (step)(1); }"})
    reject(code, unsupported_designator, code.rfind("step"));
  constexpr std::string_view later = "int f(void) { return (missing)(1); } int missing(int);";
  reject(later, unresolved_function, later.find("missing"));
  const auto excessive = "int tick(void); int f(void) { return " + std::string(128, '(') + "tick" +
                         std::string(128, ')') + "(); }";
  reject(excessive, c23::IntExpressionProblem::nested_too_deeply, excessive.find('(', excessive.find("return")));
  constexpr std::string_view hidden = "int step(int); int run(int step) { step(1); return 0; }";
  reject(hidden, unsupported_designator, hidden.rfind("step"));
  constexpr std::string_view object = "int step(void); int run(void) { int step=1; step(); return 0; }";
  reject(object, unsupported_designator, object.rfind("step"));
  constexpr std::string_view absent = "int run(void) { missing(); return 0; }";
  reject(absent, unresolved_function, absent.find("missing"));
  constexpr std::string_view arity = "int step(int); int run(void) { step(); return 0; }";
  reject(arity, wrong_argument_count, arity.rfind("step()") + sizeof("step(") - 1);
  constexpr std::string_view bad_call = "int step(int); int run(int i) { i++, step(); return i; }";
  reject(bad_call, wrong_argument_count, bad_call.rfind(')'));
  constexpr std::string_view bad_step = "int run(int i) { for (; i; --i, absent(i)) ; return i; }";
  reject(bad_step, unresolved_function, bad_step.find("absent"));
  {
    constexpr std::string_view no_value = "void tick(void); void f(void) { tick()[0]++; }";
    reject(no_value, unexpected_token_after_call, no_value.find('['));
    using enum c23::IntExpressionProblem;
    constexpr std::string_view frozen = "const int *base(void); void f(void) { base()[0] = 1; }";
    reject(frozen, invalid_assignment_target, frozen.find('='));
    constexpr std::string_view step = "const int *base(void); void f(void) { base()[0]++; }";
    reject(step, invalid_update_target, step.find("++"));
    for (const std::string_view text : {"int value(void); void f(void) { value()[0] = 1; }",
                                        "void *value(void); void f(void) { value()[0]++; }"})
      reject(text, unsupported_identifier_operand, text.find('['));
  }
  constexpr std::string_view suffix = "int step(int); int run(void) { step(4) + 1; return 0; }";
  const auto input = pp::preprocess(session, suffix, file);
  const auto parsed = analyze(input.region);
  check(parsed && parsed->size() == 2 && parsed->back().definition, "discard the sum after a non-void call");
  constexpr std::string_view bad_suffix = "void step(int); int run(void) { step(4) + 1; return 0; }";
  reject(bad_suffix, unexpected_token_after_call, bad_suffix.find('+'));
  constexpr std::string_view value = "void step(int); int run(void) { return step(4); }";
  reject(value, unsupported_prototype, value.rfind("step"));

  // N3096 §§6.5.2.2 and 6.5.17. A void call already has the
  // discarded type. Retain its effect and its position in the comma chain.
  {
    constexpr std::string_view text =
        "void step(void); void tick(void); int take(int); int pair(int,int); "
        "int direct(void) { return step(), 1; } "
        "int grouped(void) { return take((step(), tick(), 2)); } "
        "int sibling(void) { return pair((step(), 2), 3); }";
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->size() == 7 && (*tu)[4].definition &&
          (*tu)[5].definition && (*tu)[6].definition, text);
    if (tu && tu->size() == 7 && (*tu)[4].definition && (*tu)[5].definition && (*tu)[6].definition) {
      const auto integer = ast::builtin(in, B::int_);
      const auto nothing = ast::builtin(in, B::void_);
      const auto raw_call = [&](ast::NodeId id, unsigned callee) {
        return in.ast.is<ast::Call>(id) && in.ast.get<ast::Call>(id).info.type == nothing &&
               in.ast.get<ast::Call>(id).function == (*tu)[callee].declaration.entity && in.ast.width(id) == 3;
      };
      const auto sequence = [&](ast::NodeId id, int value, ast::u32 offset) {
        const auto comma = in.ast.get<ast::OrderedBinary>(id);
        check(comma.op == ast::OrderedOp::comma && comma.info.type == integer &&
              comma.info.category == ast::ValueCategory::prvalue && comma.lhs.at == 0 &&
              comma.rhs.at == offset && in.ast.width(id) == offset + 1 &&
              in.ast.get<ast::Literal>(comma.rhs.id).value == ast::int_value(in, target, integer, value), text);
        return comma.lhs.id;
      };
      const auto direct = returned_expression(in, *(*tu)[4].definition);
      check(raw_call(sequence(direct, 1, 4), 0), "a direct void call precedes the returned integer");

      const auto grouped = in.ast.get<ast::Call>(returned_expression(in, *(*tu)[5].definition));
      const auto args = in.ast.children(grouped.args);
      check(grouped.function == (*tu)[2].declaration.entity && args.size() == 1 && args[0].at == 2, text);
      if (args.size() == 1) {
        const auto inner = sequence(in.ast.get<ast::Paren>(args[0].id).operand.id, 2, 8);
        const auto pair = in.ast.get<ast::OrderedBinary>(inner);
        check(pair.op == ast::OrderedOp::comma && pair.info.type == nothing && in.ast.width(inner) == 7 &&
              pair.lhs.at == 0 && pair.rhs.at == 4 && raw_call(pair.lhs.id, 0) && raw_call(pair.rhs.id, 1),
              "the intermediate void sequence retains each call once in source order");
      }
      const auto sibling = returned_expression(in, *(*tu)[6].definition);
      check(in.ast.is<ast::UnsequencedCall>(sibling), "the inner call still contributes an argument effect");
      if (in.ast.is<ast::UnsequencedCall>(sibling)) {
        const auto outer = in.ast.get<ast::UnsequencedCall>(sibling);
        const auto operands = in.ast.children(outer.args);
        check(outer.function == (*tu)[3].declaration.entity && operands.size() == 2 &&
              operands[0].at == 2 && operands[1].at == 10 &&
              raw_call(sequence(in.ast.get<ast::Paren>(operands[0].id).operand.id, 2, 4), 0), text);
      }
    }
  }
  for (const std::string_view text : {"void step(void); int f(void) { return (step()); }",
                                      "void step(void); void f(void) { (step()) + 1; }",
                                      "void step(void); int f(int n) { if ((step())) n++; return n; }"})
    reject(text, c23::IntExpressionProblem::unsupported_token, text.rfind("(step"));
  for (const std::string_view text : {"int f(int n) { return ((void)n); }",
                                      "int f(int n) { return n, ((void)n); }"})
    reject(text, c23::IntExpressionProblem::unsupported_token, text.find("((void)"));
  for (const std::string_view text : {
           "void step(void); int run(void) { return 1, step(); }",
           "void step(void); void f(int n) { n = (step()); }",
           "void step(void); int take(int); int run(void) { return take((1, step())); }",
           "void step(void); int pair(int,int); int run(void) { return pair(step(), 2); }",
           "void step(void); int pair(int,int); int run(void) { return pair((step()), 2); }",
           "void step(void); int run(void) { return 1 + step(), 2; }"})
    reject(text, unsupported_prototype, text.rfind("step"));
  constexpr std::string_view comma_arity = "int pair(int,int); int run(void) { return pair((1, 2)); }";
  reject(comma_arity, wrong_argument_count, comma_arity.rfind(')'));
  constexpr std::string_view operand = "void step(int); int run(void) { return 1 + step(4); }";
  reject(operand, unsupported_prototype, operand.rfind("step"));
  constexpr std::string_view argument = "void step(int); int run(void) { step(step(4)); return 0; }";
  reject(argument, unsupported_prototype, argument.rfind("step"));
  constexpr std::string_view returned = "void run(void) { return 42; }";
  reject(returned, c23::IntReturnBodyProblem::value_in_void_return, returned.find("42"));
  constexpr std::string_view void_expression = "void step(void); void run(void) { return step(); }";
  reject(void_expression, c23::IntReturnBodyProblem::value_in_void_return, void_expression.rfind("step"));

  constexpr std::string_view repeated = "void step(int); int run(void) { step(4); step(5); return 0; }";
  const auto repeated_input = pp::preprocess(session, repeated, file);
  const auto twice = analyze(repeated_input.region);
  check(twice && twice->size() == 2 && twice->back().definition,
        "admit consecutive direct call statements before the return");
  if (twice && twice->size() == 2 && twice->back().definition) {
    const auto& body = *twice->back().definition;
    const auto statements = in.ast.children(in.ast.get<ast::Compound>(body.body.tree).stmts);
    check(statements.size() == 3 && in.ast.is<ast::ExprStmt>(statements[0].id) &&
          in.ast.is<ast::ExprStmt>(statements[1].id) && in.ast.is<ast::Return>(statements[2].id) &&
          repeated_input.region.locs[body.begin + statements[0].at].offset == repeated.find("step(4)") &&
          repeated_input.region.locs[body.begin + statements[1].at].offset == repeated.find("step(5)"),
          "keep both full expressions in source order and retain the written return");
  }

  // N3096 §§6.5.2.2, 6.8.3 and 6.8.6.4. Reaching the closing brace
  // has no written return, while return; has a location and no operand.
  for (const bool explicit_return : {false, true}) {
    const auto text = std::format("int next(void); void sink(int, int); void notify(int n) {{ sink(next(), n); {} }}",
                                  explicit_return ? "return;" : "");
    const auto input = pp::preprocess(session, text, file);
    const auto parsed = analyze(input.region);
    check(input.diags.empty() && parsed && parsed->size() == 3 && parsed->back().definition, text);
    if (!parsed || parsed->size() != 3 || !parsed->back().definition) continue;
    const auto& fn = *parsed->back().definition;
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    check(stmts.size() == (explicit_return ? 2u : 1u) && in.ast.is<ast::ExprStmt>(stmts.front().id), text);
    if (stmts.size() != (explicit_return ? 2u : 1u) || !in.ast.is<ast::ExprStmt>(stmts.front().id)) continue;
    const auto expr = in.ast.get<ast::ExprStmt>(stmts.front().id).expr;
    check(in.ast.is<ast::UnsequencedCall>(expr.id), "a nested argument and a sibling retain C evaluation order");
    if (in.ast.is<ast::UnsequencedCall>(expr.id)) {
      const auto call = in.ast.get<ast::UnsequencedCall>(expr.id);
      const auto args = in.ast.children(call.args);
      check(ast::is_void(in, call.info.type) && call.function == (*parsed)[1].declaration.entity &&
            args.size() == 2 && in.ast.is<ast::Call>(args[0].id) &&
            in.ast.get<ast::Call>(args[0].id).function == parsed->front().declaration.entity,
            "only the inner call supplies an integer value");
    }
    if (explicit_return) {
      const auto last = stmts.back();
      check(in.ast.is<ast::Return>(last.id) && in.ast.get<ast::Return>(last.id).value.id == ast::NodeId::none &&
            in.ast.width(last.id) == 2 && input.region.locs[fn.begin + last.at].offset == text.find("return"),
            "the shared return node spans the keyword and semicolon with no value child");
    }
  }
  const auto empty = pp::preprocess(session, "void empty(void) {}", file);
  const auto empty_tu = analyze(empty.region);
  check(empty_tu && empty_tu->size() == 1 && empty_tu->front().definition &&
        in.ast.get<ast::Compound>(empty_tu->front().definition->body.tree).stmts.size == 0,
        "an empty void body has no synthetic return");

  constexpr std::string_view missing_body = "static int step(int); int run(void) { step(4); return 0; }";
  const auto missing_input = pp::preprocess(session, missing_body, file);
  const auto missing = analyze(missing_input.region);
  const auto* problem = missing ? nullptr : std::get_if<c23::TranslationUnitProblem>(&missing.error().failure);
  check(problem && *problem == c23::TranslationUnitProblem::missing_internal_function_definition &&
        missing_input.region.locs[missing.error().at.offset].offset == missing_body.rfind("step") &&
        missing.error().previous &&
        missing_input.region.locs[missing.error().previous->offset].offset == missing_body.find("step"),
        "the discarded call still requires the used internal function's definition");
}

// N3096 §§6.2.1, 6.5.3.4, 6.7.7 and 6.7.8. A nearer ordinary
// identifier changes which grammar applies to the parenthesized operand.
void sizeof_typedef_names() {
  const auto& target = ast::x86_64_linux;
  constexpr auto file = "/c23-unit/sizeof-names.c";
  constexpr ast::ItemId item{1};
  ast::Interners in;
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena)
        .transform(function_declarations);
  };
  {
    const auto local_types = pp::preprocess(session,
        "#include \"sizeof-types.h\"\n"
        "int probe(void) { { int Capacity; Capacity = 4; } "
        "Capacity n; n = 8; for (Capacity i; n; --n) { i = n; } return n; }", file);
    const auto functions = analyze(local_types.region);
    check(local_types.diags.empty() && functions && functions->size() == 1 && functions->front().definition,
          "an uninitialized local hides the typedef until its scope ends");
    if (functions && functions->size() == 1 && functions->front().definition) {
      const auto slots = in.seqs.elements(functions->front().definition->body.locals);
      const auto wide = ast::builtin(in, ast::Builtin::unsigned_long);
      check(slots.size() == 3 && slots[0].type == ast::builtin(in, ast::Builtin::int_) &&
            slots[1].type == wide && slots[2].type == wide &&
            std::ranges::all_of(slots, [](const auto& slot) { return bool(slot.flags & ast::local_flag::indeterminate); }),
            "the restored alias supplies both block and for-clause types without inventing initializers");
    }
  }
  const auto input = pp::preprocess(session,
      "#include \"sizeof-types.h\"\n"
      "int direct(void) { return sizeof(Capacity); }\n"
      "int parameter(int Capacity) { return sizeof(Capacity); }\n"
      "int local(void) { int Capacity = 3; return sizeof((Capacity)); }\n"
      "int restored(void) { { int Capacity = 1; } return sizeof(Capacity); }\n"
      "int stores(void) { int result=0; result=sizeof(Capacity); if (sizeof(Capacity)==8) return result; return 0; }\n"
      "int self(void) { int Capacity = sizeof(Capacity); return Capacity; }\n",
      file);
  const auto result = analyze(input.region);
  check(input.diags.empty() && result && result->size() == 6,
        "read a header alias in returns, assignments, conditions and initializers");
  if (result && result->size() == 6) {
    const auto size_type = ast::builtin(in, target.size_type);
    constexpr std::array<std::pair<ast::u64, ast::u32>, 4> sizes{{{8, 4}, {4, 4}, {4, 6}, {8, 4}}};
    for (std::size_t index = 0; index < sizes.size(); ++index) {
      const auto& fn = (*result)[index];
      if (!fn.definition) {
        check(false, "retain the function definition with the sized expression");
        continue;
      }
      const auto expression = returned_expression(in, *fn.definition);
      const bool converted = in.ast.is<ast::ImplicitConversion>(expression);
      check(converted, "the int return converts the original size_t constant");
      if (!converted) continue;
      const auto literal = in.ast.get<ast::ImplicitConversion>(expression).operand.id;
      const auto [size, width] = sizes[index];
      const auto expected = ast::int_value(in, target, size_type, ast::Bits128{size, 0});
      check(in.ast.is<ast::Literal>(literal) && in.ast.width(literal) == width &&
            in.ast.get<ast::Literal>(literal).info.type == size_type &&
            in.ast.get<ast::Literal>(literal).value == expected,
            "read the typedef size only when no nearer object owns the name");
    }
    const auto& self = result->back().definition;
    check(self.has_value(), "the parameterless function has a body");
    if (self) {
      const auto locals = in.seqs.elements(self->body.locals);
      check(locals.size() == 1, "the nearer object is in scope in its own initializer");
      if (locals.size() == 1) {
        const auto init = in.ast.get<ast::LocalVar>(locals.front().decl).init.id;
        const auto operand = in.ast.get<ast::ImplicitConversion>(init).operand.id;
        check(in.ast.is<ast::Literal>(operand) &&
              in.ast.get<ast::Literal>(operand).value == ast::int_value(in, target, size_type, 4),
              "sizeof in an initializer sees the new int and does not read its value");
      }
    }
  }

  using enum c23::IntExpressionProblem;
  const auto reject = [&](std::string_view source, std::string_view token, c23::IntExpressionProblem expected,
                          std::string_view anchor = "sizeof") {
    const auto invalid = pp::preprocess(session, source, file);
    const auto rejected = analyze(invalid.region);
    const auto* problem = rejected ? nullptr : std::get_if<c23::IntReturnBodyError>(&rejected.error().failure);
    check(invalid.diags.empty() && problem && has_return_problem(*problem, expected) &&
          rejected.error().at.offset < invalid.region.tokens.size() &&
          invalid.region.spelling(invalid.region.tokens[rejected.error().at.offset]) == token &&
          invalid.region.locs[rejected.error().at.offset].offset == source.find(token, source.find(anchor) + anchor.size()), source);
  };
  reject("int probe(void) { return sizeof(Later); } typedef long Later;", "Later", unresolved_identifier);
  reject("typedef long Capacity; int probe(void) { return sizeof Capacity; }", "Capacity", unresolved_identifier);
  // N3096 §6.5.4. (Capacity) starts a cast. The outer closing
  // parenthesis is where its required operand is missing.
  reject("typedef long Capacity; int probe(void) { return sizeof((Capacity)); }", ")", expected_expression,
         "sizeof((Capacity)");
  reject("int probe(void) { return sizeof(void); }", "void", incomplete_sizeof_type);
  reject("int probe(void) { return sizeof((void)0); }", "(", incomplete_sizeof_type);
  reject("int probe(void) { return sizeof((void)0) + 1; }", "(", incomplete_sizeof_type);
  reject("int probe(int *p) { return sizeof((void)0)[p]; }", "(", unsupported_token);
  reject("int probe(void) { return sizeof((void)0 + 1); }", "void", unsupported_body_int_cast_type);
  reject("int probe(void) { return sizeof((void)missing, (char)1); }", "missing", unresolved_identifier);
  reject("typedef void Empty; int probe(void) { return sizeof(Empty); }", "Empty", incomplete_sizeof_type);
  reject("typedef float Real; int probe(void) { return sizeof(Real); }", "Real", unsupported_sizeof_operand);
  reject("typedef float *FP; int probe(void) { return sizeof(FP); }", "FP", unsupported_sizeof_operand);
  reject("int probe(void) { return sizeof(Row); } typedef int Row[3];", "Row", unresolved_identifier);
  reject("typedef short Capacity; int probe(int n) { return sizeof(Capacity[n]); }", "n", unresolved_identifier);
  reject("int f(void) { return sizeof(int[]); }", "]", unsupported_sizeof_operand);
  reject("int f(void) { return sizeof(int[2 - 2]); }", "2", unsupported_sizeof_operand);
  reject("int f(void) { return sizeof(int[-1]); }", "-", unsupported_sizeof_operand);
  reject("int f(void) { return sizeof(int[3); }", ")", unsupported_sizeof_operand);
  reject("int f(void) { return sizeof(int[1ULL << 62]); }", "1ULL", unsupported_sizeof_operand);
  reject("int f(void) { return sizeof(int[2 + missing]); }", "missing", unresolved_identifier);

  // N3096 §§6.5.3.4, 6.6, 6.7.6.1–2 and 6.7.7. A fixed row
  // must be well formed even when only its pointer size is requested.
  reject("int f(void) { return sizeof(int (*)[0]); }", "0", unsupported_sizeof_operand);
  reject("int f(void) { return sizeof(int (*)[2][-1]); }", "-", unsupported_sizeof_operand);
  reject("int f(void) { return sizeof(int (*)[1ULL << 62]); }", "1ULL", unsupported_sizeof_operand);
  reject("int f(void) { return sizeof(int (*)[3); }", ")", unsupported_sizeof_operand, "sizeof(int (*)[3");
  // Subset guards for incomplete and variably modified rows.
  reject("int f(void) { return sizeof(int (*)[]); }", "]", unsupported_sizeof_operand);
  reject("int f(int n) { return sizeof(int (*)[n]); }", "n", unresolved_identifier, "sizeof(int (*)[");

  // Dimension count includes the array already supplied by the alias.
  for (const bool alias : {false, true}) {
    const std::string prefix = alias ? "typedef int Row[1]; int f(void) { return sizeof(Row" :
                                       "int f(void) { return sizeof(int";
    for (const auto group : {"", " (*)"}) {
      auto row = prefix + group;
      for (unsigned i = unsigned(alias); i < 32; ++i) row += "[1]";
      const auto limit = pp::preprocess(session, row + "); }", file);
      check(limit.diags.empty() && analyze(limit.region), "allow 32 fixed dimensions including the base type");
      const auto overflow = pp::preprocess(session, row + "[1]); }", file);
      const auto rejected = analyze(overflow.region);
      const auto* error = rejected ? nullptr : std::get_if<c23::IntReturnBodyError>(&rejected.error().failure);
      check(overflow.diags.empty() && error && has_return_problem(*error, unsupported_sizeof_operand) &&
            overflow.region.site(error->token).offset == row.size(), "reject the first surplus dimension");
    }
  }
  // Nesting a type name in a bound must not reset the expression depth.
  std::string nested = "1";
  for (unsigned i = 0; i < 130; ++i) nested = "sizeof(char[" + nested + "])";
  const auto deep = pp::preprocess(session, "int f(void) { return " + nested + "; }", file);
  const auto result_depth = analyze(deep.region);
  const auto* depth = result_depth ? nullptr : std::get_if<c23::IntReturnBodyError>(&result_depth.error().failure);
  check(deep.diags.empty() && depth && has_return_problem(*depth, nested_too_deeply),
        "bound parsing shares the enclosing expression depth limit");
}

// N3096 §§6.2.1, 6.5.4 and 6.7.7–8. A visible typedef introduces
// a type name. A nearer object leaves the same tokens grouped.
void integer_typedef_casts() {
  constexpr auto file = "/c23-unit/cast.c";
  constexpr ast::ItemId item{1};
  const auto& target = ast::x86_64_linux;
  HeaderHost host;
  ast::Interners in;
  const auto integer = ast::builtin(in, ast::Builtin::int_);
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, ast::seed(file), item, region, &arena);
    };
    using B = ast::Builtin;
    using K = ast::ConversionKind;
    struct Cast { std::string_view base, written; B kind; ast::u32 prefix; };
    for (const auto& [base, written, kind, prefix] : std::array{
             Cast{"unsigned char", "T", B::unsigned_char, 3},
             Cast{"const unsigned char", "T volatile", B::unsigned_char, 4},
             Cast{"volatile short", "const T", B::short_, 4},
             Cast{"_Bool", "const T", B::bool_, 4},
             Cast{"int", "T", B::int_, 3}}) {
      const auto text = std::format("typedef {} Base; typedef Base T; int f(int n) {{ return (int)({})n * 3; }}",
                                    base, written);
      const auto input = pp::preprocess(session, text, file);
      const auto unit = analyze(input.region);
      check(input.diags.empty() && unit && unit->functions.size() == 1 && unit->functions.front().definition, text);
      if (!unit || unit->functions.size() != 1 || !unit->functions.front().definition) continue;
      const auto id = returned_expression(in, *unit->functions.front().definition);
      if (!in.ast.is<ast::Binary>(id)) { check(false, text); continue; }
      const auto product = in.ast.get<ast::Binary>(id);
      const auto outer = in.ast.get<ast::ImplicitConversion>(product.lhs.id);
      const auto cast = in.ast.get<ast::ImplicitConversion>(outer.operand.id);
      const auto read = in.ast.get<ast::ImplicitConversion>(cast.operand.id);
      check(product.op == ast::BinaryOp::mul && product.rhs.at == prefix + 5 &&
            in.ast.width(product.lhs.id) == prefix + 4 && outer.info.type == integer && outer.operand.at == 3 &&
            cast.info.type == ast::builtin(in, kind) && cast.info.category == ast::ValueCategory::prvalue &&
            cast.conversion == (kind == B::bool_ ? K::boolean : K::integral) && cast.operand.at == prefix &&
            in.ast.width(outer.operand.id) == prefix + 1 && read.conversion == K::lvalue_to_rvalue &&
            read.info.type == integer && in.ast.width(cast.operand.id) == 1, text);
    }

    // N3096 §§6.3.2.3 and 6.5.4. Explicit casts can change pointee
    // qualification. A typedef still contributes its own written width.
    struct PointerCast { std::string_view from, written; bool to_const; ast::u32 prefix; };
    for (const auto& [from, written, to_const, prefix] : std::array{
             PointerCast{"void", "int *", false, 4}, PointerCast{"const void", "P", false, 3},
             PointerCast{"void", "const I *", true, 5}, PointerCast{"int", "P", false, 3},
             PointerCast{"int", "const int *", true, 5}, PointerCast{"const int", "I *", false, 4}}) {
      const auto text = std::format(
          "typedef int I; typedef I *P; {}int *f({} *p) {{ return ({})p; }}", to_const ? "const " : "", from, written);
      const auto tokens = pp::preprocess(session, text, file);
      const auto parsed = analyze(tokens.region);
      check(tokens.diags.empty() && parsed && parsed->functions.size() == 1 && parsed->functions[0].definition, text);
      if (!parsed || parsed->functions.size() != 1 || !parsed->functions[0].definition) continue;
      const auto& fn = *parsed->functions[0].definition;
      const auto id = returned_expression(in, fn);
      const auto cast = in.ast.get<ast::ImplicitConversion>(id);
      const auto read = in.ast.get<ast::ImplicitConversion>(cast.operand.id);
      const auto source = ast::builtin(in, from.ends_with("void") ? B::void_ : B::int_,
                                       from.starts_with("const") ? ast::Cv::const_ : ast::Cv::none);
      const auto dest = to_const ? ast::with_cv(integer, ast::Cv::const_) : integer;
      check(in.canonical(cast.info.type) == ast::pointer_to(in, dest) &&
            cast.info.category == ast::ValueCategory::prvalue &&
            cast.conversion == (from.ends_with("void") ? K::pointer : K::qualification) &&
            cast.operand.at == prefix && in.ast.width(id) == prefix + 1 &&
            tokens.region.site(fn.begin + 2 + prefix).offset == text.rfind("p;"), text);
      check(read.conversion == K::lvalue_to_rvalue && read.info.type == ast::pointer_to(in, source) &&
            read.operand.at == 0 && in.ast.get<ast::LocalRef>(read.operand.id).local == 0, text);
    }

    // N3096 §§6.3.2.3/7, 6.5/6–7 and 6.5.4. A character pointer
    // may inspect the bytes of an object regardless of its declared type.
    struct ByteCast {
      std::string_view result, written;
      B kind;
      ast::u32 prefix;
      bool frozen;
    };
    for (const auto& [result, written, kind, prefix, frozen] : std::array{
             ByteCast{"char", "char *", B::char_, 4, false},
             ByteCast{"signed char", "signed char *", B::signed_char, 5, false},
             ByteCast{"unsigned char", "unsigned char *", B::unsigned_char, 5, false},
             ByteCast{"const unsigned char", "const unsigned char *", B::unsigned_char, 6, true},
             ByteCast{"const unsigned char", "const Byte *", B::unsigned_char, 5, true},
             ByteCast{"unsigned char", "Bytes", B::unsigned_char, 3, false}}) {
      const auto text = std::format("typedef unsigned char Byte; typedef Byte *Bytes; "
                                    "{} *f({}int *p) {{ return ({})p; }}",
                                    result, frozen ? "" : "const ", written);
      const auto input = pp::preprocess(session, text, file);
      const auto parsed = analyze(input.region);
      check(input.diags.empty() && parsed && parsed->functions.size() == 1 && parsed->functions.front().definition, text);
      if (!parsed || parsed->functions.size() != 1 || !parsed->functions.front().definition) continue;
      const auto& fn = *parsed->functions.front().definition;
      const auto result_id = returned_expression(in, fn);
      const auto cast = in.ast.get<ast::ImplicitConversion>(result_id);
      const auto read = in.ast.get<ast::ImplicitConversion>(cast.operand.id);
      const auto element = ast::builtin(in, kind, frozen ? ast::Cv::const_ : ast::Cv::none);
      const auto source = frozen ? integer : ast::with_cv(integer, ast::Cv::const_);
      check(cast.conversion == K::reinterpret && cast.info.category == ast::ValueCategory::prvalue &&
            in.canonical(cast.info.type) == ast::pointer_to(in, element) && cast.operand.at == prefix &&
            in.ast.width(result_id) == prefix + 1 && input.region.site(fn.begin + 2 + prefix).offset == text.rfind("p;") &&
            read.conversion == K::lvalue_to_rvalue && read.info.type == ast::pointer_to(in, source) &&
            in.ast.get<ast::LocalRef>(read.operand.id).local == 0, text);
    }

    constexpr std::string_view indexed = "int f(int *p) { return ((unsigned char *)p)[0]; }";
    const auto direct_read = pp::preprocess(session, indexed, file);
    check(direct_read.diags.empty() && analyze(direct_read.region), indexed);

    // Keep both byte offsets and the final typed read without assuming
    // which byte of an unsigned integer is the least significant.
    constexpr std::string_view copy =
        "unsigned f(unsigned *p) { unsigned char *bytes = (unsigned char *)p; "
        "bytes[1] = bytes[2]; return *p; }";
    const auto copy_input = pp::preprocess(session, copy, file);
    const auto copied = analyze(copy_input.region);
    check(copy_input.diags.empty() && copied && copied->functions.size() == 1 && copied->functions.front().definition,
          copy);
    if (copied && copied->functions.size() == 1 && copied->functions.front().definition) {
      const auto& fn = *copied->functions.front().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      const auto byte = ast::builtin(in, B::unsigned_char);
      const auto bytes = ast::pointer_to(in, byte);
      check(slots.size() == 2 && slots[1].type == bytes && stmts.size() == 3, copy);
      if (slots.size() == 2 && stmts.size() == 3) {
        const auto init = in.ast.get<ast::LocalVar>(slots[1].decl).init;
        const auto discard = in.ast.get<ast::ImplicitConversion>(in.ast.get<ast::ExprStmt>(stmts[1].id).expr.id);
        const auto store = in.ast.get<ast::ScalarAssign>(discard.operand.id);
        const auto load = in.ast.get<ast::ImplicitConversion>(store.rhs.id);
        check(in.ast.get<ast::ImplicitConversion>(init.id).conversion == K::reinterpret &&
              store.op == ast::AssignOp::assign && store.info.type == byte &&
              load.conversion == K::lvalue_to_rvalue && load.info.type == byte, copy);
        const auto cell = [&](ast::NodeId id, int offset) {
          const auto deref = in.ast.get<ast::Unary>(id);
          const auto add = in.ast.get<ast::Binary>(deref.operand.id);
          const auto base = in.ast.get<ast::ImplicitConversion>(add.lhs.id);
          check(deref.op == ast::UnaryOp::deref && deref.info.type == byte && add.op == ast::BinaryOp::add &&
                add.info.type == bytes && in.ast.get<ast::LocalRef>(base.operand.id).local == 1 &&
                in.ast.get<ast::Literal>(add.rhs.id).value == ast::int_value(in, target, integer, offset), copy);
        };
        cell(store.lhs.id, 1);
        cell(load.operand.id, 2);
        const auto reload = in.ast.get<ast::ImplicitConversion>(returned_expression(in, fn));
        const auto original = in.ast.get<ast::Unary>(reload.operand.id);
        check(reload.conversion == K::lvalue_to_rvalue && reload.info.type == ast::builtin(in, B::unsigned_int) &&
              original.op == ast::UnaryOp::deref && original.info.type == reload.info.type, copy);
      }
    }

    // Integer zero and a null void pointer reach the same destination
    // through different conversions. Neither typed result is a null pointer constant.
    constexpr std::string_view nulls =
        "typedef int *P; int *direct(void) { return (P)0; } int *nested(void) { return (int *)(void *)0; }";
    const auto null_input = pp::preprocess(session, nulls, file);
    const auto casts = analyze(null_input.region);
    check(null_input.diags.empty() && casts && casts->functions.size() == 2 &&
          casts->functions[0].definition && casts->functions[1].definition, nulls);
    if (casts && casts->functions.size() == 2 && casts->functions[0].definition && casts->functions[1].definition) {
      const auto direct = returned_expression(in, *casts->functions[0].definition);
      const auto nested = returned_expression(in, *casts->functions[1].definition);
      const auto pointer = ast::pointer_to(in, integer);
      const auto zero = in.ast.get<ast::ImplicitConversion>(direct);
      const auto outer = in.ast.get<ast::ImplicitConversion>(nested);
      const auto inner = in.ast.get<ast::ImplicitConversion>(outer.operand.id);
      check(in.canonical(zero.info.type) == pointer && zero.conversion == K::null_pointer &&
            zero.operand.at == 3 && in.ast.width(direct) == 4 &&
            in.ast.get<ast::Literal>(zero.operand.id).value == ast::int_value(in, target, integer, 0), nulls);
      check(outer.info.type == pointer && outer.conversion == K::pointer &&
            outer.operand.at == 4 && in.ast.width(nested) == 9 &&
            inner.info.type == ast::pointer_to(in, ast::builtin(in, B::void_)) &&
            inner.conversion == K::null_pointer && inner.operand.at == 4 && inner.operand.id == zero.operand.id, nulls);
    }

    constexpr std::string_view scopes =
        "typedef unsigned char T; int param(int T) { return (T) + 7; } "
        "int local(void) { { int T = 4; int x = (T) + 7; } return (T) + 7; }";
    const auto input = pp::preprocess(session, scopes, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->functions.size() == 2 &&
          unit->functions[0].definition && unit->functions[1].definition, scopes);
    if (unit && unit->functions.size() == 2 && unit->functions[0].definition && unit->functions[1].definition) {
      const auto grouped = [&](ast::NodeId id) {
        if (!in.ast.is<ast::Binary>(id)) return false;
        const auto add = in.ast.get<ast::Binary>(id);
        return add.op == ast::BinaryOp::add && add.rhs.at == 4 && in.ast.is<ast::ImplicitConversion>(add.lhs.id) &&
               in.ast.is<ast::Paren>(in.ast.get<ast::ImplicitConversion>(add.lhs.id).operand.id);
      };
      const auto& local = *unit->functions[1].definition;
      const auto slots = in.seqs.elements(local.body.locals);
      check(grouped(returned_expression(in, *unit->functions[0].definition)) && slots.size() == 2 &&
            grouped(in.ast.get<ast::LocalVar>(slots.back().decl).init.id), "a hidden alias denotes an object");
      const auto result = returned_expression(in, local);
      if (!in.ast.is<ast::ImplicitConversion>(result)) { check(false, scopes); continue; }
      const auto inner = in.ast.get<ast::ImplicitConversion>(result).operand.id;
      check(in.ast.is<ast::ImplicitConversion>(inner) &&
            in.ast.get<ast::ImplicitConversion>(inner).info.type == ast::builtin(in, B::unsigned_char) &&
            in.ast.is<ast::Unary>(in.ast.get<ast::ImplicitConversion>(inner).operand.id),
            "leaving the block restores the cast of unary plus");
    }

    using Problem = c23::IntExpressionProblem;
    const auto reject = [&](std::string_view text, std::string_view token,
                            Problem reason = Problem::unsupported_body_int_cast_type) {
      const auto source = pp::preprocess(session, text, file);
      const auto invalid = analyze(source.region);
      const auto* error = invalid ? nullptr : std::get_if<c23::IntReturnBodyError>(&invalid.error().failure);
      check(source.diags.empty() && error && has_return_problem(*error, reason) &&
            invalid.error().at.item == item && error->token == invalid.error().at.offset &&
            source.region.site(error->token).offset == text.rfind(token), text);
    };
    reject("typedef int *P; int f(void) { return (P)0; }", "(P)", Problem::unsupported_identifier_operand);
    reject("typedef int *P; int *f(short *q) { return (P)q; }", "q;");
    reject("int *f(unsigned int *q) { return (int *)q; }", "q;");
    reject("int *f(unsigned char *q) { return (int *)q; }", "q;");
    reject("void f(int *q, unsigned char *p) { p = q; }", "q;", Problem::unsupported_pointer_assignment);
    reject("int f(int *p) { return ((const unsigned char *)p)[1] = 0; }", "=",
           Problem::invalid_assignment_target);
    reject("int *f(int n, int *p) { return n ? p : (char *)0; }", "?",
           c23::IntExpressionProblem::invalid_pointer_conditional);
    reject("typedef float Real; int f(void) { return (Real)1; }", "Real");
    reject("typedef short T; int f(void) { return (T int)1; }", "int");
  }
}

// N3096 §§6.2.1, 6.2.3, 6.7 and 6.7.8. Typedef names participate
// in ordinary lookup but never occupy a parameter or automatic slot.
void block_scalar_typedefs() {
  constexpr auto file = "/c23-unit/block-typedefs.c";
  constexpr ast::ItemId item{1};
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
  };
  constexpr std::string_view text =
      "typedef long Word; int next(void); unsigned long f(int n) {\n"
      "  typedef unsigned short Word, Count; typedef Count Word; typedef const Word Code;\n"
      "  Code code = (Count)n;\n"
      "  { typedef char n, next, Word; Word inner = sizeof(n) + sizeof(next); }\n"
      "  Word after = next() + n; return sizeof(Word);\n"
      "} unsigned long g(void) { return sizeof(Word); }";
  const auto input = pp::preprocess(session, text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->functions.size() == 3 &&
        unit->functions[1].definition && unit->functions[2].definition, text);
  if (unit && unit->functions.size() == 3 && unit->functions[1].definition && unit->functions[2].definition) {
    const auto& fn = *unit->functions[1].definition;
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    constexpr std::array widths{7u, 4u, 5u};
    check(stmts.size() == 7, "retain the three typedef statements before the initialized object");
    for (std::size_t i = 0; i < widths.size() && i < stmts.size(); ++i) {
      const auto id = stmts[i].id;
      check(in.ast.is<ast::DeclStmt>(id) && in.ast.children(in.ast.get<ast::DeclStmt>(id).decls).empty() &&
            in.ast.width(id) == widths[i] && input.region.site(fn.begin + stmts[i].at).offset ==
                text.find(std::array{"typedef unsigned", "typedef Count", "typedef const"}[i]),
            "an empty declaration statement covers the written typedef through its semicolon");
    }
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto word = ast::builtin(in, ast::Builtin::unsigned_short);
    check(slots.size() == 4 && slots[1].type == ast::with_cv(word, ast::Cv::const_) &&
          slots[2].type == ast::builtin(in, ast::Builtin::char_) && slots[3].type == word,
          "the parameter and three objects keep their canonical types across nested alias scopes");
    if (slots.size() == 4) {
      const auto init = [&](unsigned i) { return in.ast.get<ast::LocalVar>(slots[i].decl).init.id; };
      const auto cast = in.ast.get<ast::ImplicitConversion>(init(1));
      check(cast.info.type == word && cast.conversion == ast::ConversionKind::integral && cast.operand.at == 3,
            "a local alias in a cast resolves to the unqualified integer type");
      const auto sizes = in.ast.get<ast::Binary>(in.ast.get<ast::ImplicitConversion>(init(2)).operand.id);
      const auto one = ast::int_value(in, target, target.size_type, 1);
      check(in.ast.get<ast::Literal>(sizes.lhs.id).value == one && in.ast.get<ast::Literal>(sizes.rhs.id).value == one,
            "both hidden names resolve to char within sizeof");
      const auto sum = in.ast.get<ast::Binary>(in.ast.get<ast::ImplicitConversion>(init(3)).operand.id);
      const auto read = in.ast.get<ast::ImplicitConversion>(sum.rhs.id);
      check(in.ast.get<ast::Call>(sum.lhs.id).function == unit->functions[0].declaration.entity &&
            in.ast.get<ast::LocalRef>(read.operand.id).local == 0,
            "leaving the nested block restores the function and parameter hidden by typedefs");
    }
    const auto size_is = [&](const auto& definition, int bytes) {
      const auto result = returned_expression(in, definition);
      return in.ast.is<ast::Literal>(result) &&
             in.ast.get<ast::Literal>(result).value == ast::int_value(in, target, target.size_type, bytes);
    };
    check(size_is(fn, 2) && size_is(*unit->functions[2].definition, 8),
          "sizeof sees the restored block alias and then the file-scope alias in the next definition");
  }

  // N3096 §§6.7.6.1 and 6.7.8. Each star qualifies just its declarator.
  constexpr std::string_view mixed =
      "typedef int *const Fixed, Value, *Link; typedef Value *Link;\n"
      "int read(void) {\n"
      "  typedef Value *const Locked, Number, *P; typedef Link P;\n"
      "  typedef const Number *View; Number n = 1; P p = &n, q = p;\n"
      "  Locked lock = q; View view = lock;\n"
      "  { typedef short P; P inner = 2; }\n"
      "  P after = q; Fixed last = after; last[0] = 3; return view[0];\n"
      "}";
  const auto pointers = pp::preprocess(session, mixed, file);
  const auto aliases = analyze(pointers.region);
  check(pointers.diags.empty() && aliases && aliases->functions.size() == 1 &&
        aliases->functions.front().definition, mixed);
  if (aliases && aliases->functions.size() == 1 && aliases->functions.front().definition) {
    const auto& body = aliases->functions.front().definition->body;
    const auto slots = in.seqs.elements(body.locals);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto pointer = ast::pointer_to(in, integer);
    const auto fixed = ast::with_cv(pointer, ast::Cv::const_);
    const auto view = ast::pointer_to(in, ast::with_cv(integer, ast::Cv::const_));
    check(slots.size() == 8 && slots[0].type == integer && slots[1].type == pointer &&
          slots[2].type == pointer && slots[3].type == fixed && slots[4].type == view &&
          slots[5].type == ast::builtin(in, ast::Builtin::short_) &&
          slots[6].type == pointer && slots[7].type == fixed,
          "mixed typedefs add no slots and restore the pointer alias after a nested scalar declaration");
    if (slots.size() == 8) {
      const auto init = in.ast.get<ast::LocalVar>(slots[4].decl).init.id;
      check(in.ast.is<ast::ImplicitConversion>(init) &&
            in.ast.get<ast::ImplicitConversion>(init).conversion == ast::ConversionKind::qualification &&
            in.ast.get<ast::ImplicitConversion>(init).info.type == view,
            "initializing a pointer to const through aliases adds qualification to the pointee");
    }
  }

  const auto reject = [&](std::string_view source, std::string_view token, auto reason) {
    const auto bad = pp::preprocess(session, source, file);
    const auto rejected = analyze(bad.region);
    const auto* error = rejected ? nullptr : std::get_if<c23::IntReturnBodyError>(&rejected.error().failure);
    check(bad.diags.empty() && error && has_return_problem(*error, reason) && rejected.error().at.item == item &&
          bad.region.site(rejected.error().at.offset).offset == source.rfind(token), source);
  };
  using enum c23::IntReturnBodyProblem;
  for (const auto source : {"void f(int T) { typedef int T; }", "void f(void) { int T; typedef int T; }",
                            "void f(void) { typedef int T; int T; }", "void f(void) { typedef int T; T T; }",
                            "void f(void) { typedef int T; typedef unsigned T; }",
                            "void f(void) { typedef int T; typedef const int T; }",
                            "void f(void) { typedef int *T, T; }",
                            "void f(void) { typedef int *T; typedef int *const T; }",
                            "void f(void) { typedef int *T; typedef const int *T; }",
                            "void f(void) { int T; typedef int U, *T; }",
                            "void f(void) { int T; typedef int U, T; }"})
    reject(source, "T", duplicate_local_name);
  reject("void f(int *q) { typedef const int *P; P p = q; p[0] = 1; }", "[", unmodifiable_indexed_target);
  reject("typedef int *P; void f(int *q) { const P p = q; p = q; }", "p", unsupported_while_assignment_target);
  reject("void f(void) { typedef int A[2][0]; }", "0", unsupported_local_declarator);
  reject("void f(void) { typedef int T = 2; }", "=", unsupported_local_declarator);
  reject("int value; int f(void) { typedef short value; return value; }", "value",
         c23::IntExpressionProblem::unsupported_identifier_operand);
  reject("int next(void); int f(void) { typedef int next; return next(); }", "next",
         c23::DirectIntCallProblem::unsupported_designator);
}

// N3096 §§6.7.6/1,6, 6.7.6.1–2 and 6.7.8. Parentheses around
// an identifier preserve its binding and the locations of its initializer.
void grouped_object_declarators() {
  constexpr auto file = "/c23-unit/grouped-objects.c";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  constexpr std::string_view text =
      "typedef int ((Word)), (*(Ptr)), (Pair)[2]; typedef int *Ptr;\n"
      "extern Ptr link; Word ((root)) = 7, ((*link)) = &root, (data)[2] = {3, 4};\n"
      "extern Pair data; int *const (*(view)) = &link;\n"
      "int read(void) {\n"
      "  int ((value)) = 13, (*p) = &value, (row)[2] = {1, 2};\n"
      "  typedef int ((*Local)), ((Cells))[2];\n"
      "  Local (alias) = p; Cells (copy) = {}; int *(items)[2] = {alias, link};\n"
      "  int *((*const locked)) = &p;\n"
      "  return *items[0] + row[1] + **locked;\n"
      "}";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->objects.size() == 4 && unit->standalone_aliases.size() == 1 &&
        unit->functions.size() == 1 && unit->functions.front().definition, text);
  const auto integer = ast::builtin(in, ast::Builtin::int_);
  const auto pointer = ast::pointer_to(in, integer);
  const auto count = ast::int_value(in, target, target.size_type, 2);
  const auto pair = ast::array_of(in, target, integer, count);
  const auto pointers = ast::array_of(in, target, pointer, count);
  const auto view = ast::pointer_to(in, ast::with_cv(pointer, ast::Cv::const_));
  const auto locked = ast::with_cv(ast::pointer_to(in, pointer), ast::Cv::const_);
  if (unit && unit->objects.size() == 4 && unit->standalone_aliases.size() == 1) {
    const auto& alias = unit->standalone_aliases.front();
    check(in.names.spelling(alias.name) == "Pair" && in.canonical(alias.type) == pair &&
          input.region.site(alias.first_token).offset == text.find("Pair"), text);
    constexpr std::array names{"link", "root", "data", "view"};
    const std::array types{pointer, integer, pair, view};
    for (unsigned i = 0; i < names.size(); ++i) {
      const auto& object = unit->objects[i];
      check(in.names.spelling(object.name) == names[i] && in.canonical(object.type) == types[i] &&
            input.region.site(object.first_token).offset == text.find(names[i]) && object.initializer &&
            input.region.site(object.initializer->definition_token).offset ==
                text.find(names[i], text.find("Word ((")), names[i]);
    }
    check(unit->objects[2].first_bound == unit->objects[2].first_token, text);
  }
  if (unit && unit->functions.size() == 1 && unit->functions.front().definition) {
    const auto& fn = *unit->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    constexpr std::array names{"value", "p", "row", "alias", "copy", "items", "locked"};
    const std::array types{integer, pointer, pair, pointer, pair, pointers, locked};
    check(slots.size() == names.size(), text);
    if (slots.size() == names.size()) {
      for (unsigned i = 0; i < names.size(); ++i)
        check(in.names.spelling(slots[i].name) == names[i] && in.canonical(slots[i].type) == types[i], names[i]);
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      const auto decls = in.ast.children(in.ast.get<ast::DeclStmt>(stmts.front().id).decls);
      constexpr std::array starts{"13", "&value", "{1, 2}"};
      check(decls.size() == starts.size(), text);
      if (decls.size() == starts.size()) {
        for (unsigned i = 0; i < starts.size(); ++i) {
          const auto init = in.ast.get<ast::LocalVar>(slots[i].decl).init;
          const auto start = fn.begin + stmts.front().at + decls[i].at + init.at;
          check(decls[i].id == slots[i].decl && input.region.site(start).offset == text.find(starts[i]), starts[i]);
        }
      }
    }
  }

  using enum c23::TranslationUnitProblem;
  constexpr std::string_view conflict = "extern int ((entry)); extern int (*entry);";
  const auto tokens = pp::preprocess(conflict, file);
  const auto mismatch = analyze(tokens.region);
  const auto* problem = mismatch ? nullptr : std::get_if<c23::TranslationUnitProblem>(&mismatch.error().failure);
  check(tokens.diags.empty() && problem && *problem == incompatible_object_type && mismatch.error().previous &&
        tokens.region.site(mismatch.error().at.offset).offset == conflict.rfind("entry") &&
        tokens.region.site(mismatch.error().previous->offset).offset == conflict.find("entry"), conflict);

  for (const auto& [source, reason] : std::array{
           std::pair{"int ((broken);", unsupported_declarator},
           std::pair{"int ((array[2]));", unsupported_declarator},
           std::pair{"typedef int (Row[2]);", unsupported_typedef_declarator}}) {
    const auto bad = pp::preprocess(source, file);
    const auto result = analyze(bad.region);
    const auto* error = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
    check(bad.diags.empty() && error && *error == reason &&
          bad.region.site(result.error().at.offset).offset == std::string_view(source).find('('), source);
  }
  for (const std::string_view source : {"void f(void) { int ((broken); }", "void f(void) { int (*ptr[2]); }",
                                        "void f(void) { int (items[2]); }", "void f(void) { typedef int (*Fn)(int); }"}) {
    const auto bad = pp::preprocess(source, file);
    const auto result = analyze(bad.region);
    const auto* error = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
    check(bad.diags.empty() && error &&
          has_return_problem(*error, c23::IntReturnBodyProblem::unsupported_local_declarator) &&
          bad.region.site(error->token).offset == source.find('(', source.find('{')), source);
  }
}

// N3096 §§6.5.3.2, 6.7.6.1 and 6.7.6.3. Adjustment adds a pointer
// outside the written element type. Each indirection reads one pointer.
void nested_pointer_objects() {
  constexpr auto file = "/c23-unit/nested-pointers.c";
  constexpr ast::ItemId item{1};
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
  };
  constexpr std::string_view text =
      "typedef int *P; int read(int **); int read(int *a[]) { return **a; } "
      "int use(int *p, void *v) { typedef int **Pair; P *q = &p; static Pair saved; "
      "Pair other = (int **)v; return read(q); } "
      "unsigned long size(void) { return sizeof(P *); }";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->functions.size() == 4 && unit->functions[1].definition &&
        unit->functions[2].definition && unit->functions[3].definition, text);
  const auto integer = ast::builtin(in, ast::Builtin::int_);
  const auto pointer = ast::pointer_to(in, integer);
  const auto nested = ast::pointer_to(in, pointer);
  if (unit && unit->functions.size() == 4 && unit->functions[1].definition &&
      unit->functions[2].definition && unit->functions[3].definition) {
    const auto& read = unit->functions[1];
    const auto params = in.seqs.elements(read.definition->body.locals);
    check(read.declaration.entity == unit->functions[0].declaration.entity &&
          read.declaration.type == unit->functions[0].declaration.type &&
          params.size() == 1 && params.front().type == nested, text);
    auto id = returned_expression(in, *read.definition);
    for (const auto type : {integer, pointer}) {
      const auto load = in.ast.get<ast::ImplicitConversion>(id);
      const auto deref = in.ast.get<ast::Unary>(load.operand.id);
      check(load.conversion == ast::ConversionKind::lvalue_to_rvalue && load.info.type == type &&
            deref.op == ast::UnaryOp::deref && deref.info.type == type && deref.operand.at == 1 &&
            deref.info.category == ast::ValueCategory::lvalue, text);
      id = deref.operand.id;
    }
    const auto source = in.ast.get<ast::ImplicitConversion>(id);
    check(source.info.type == nested && in.ast.get<ast::LocalRef>(source.operand.id).local == 0, text);
    const auto& use = *unit->functions[2].definition;
    const auto slots = in.seqs.elements(use.body.locals);
    check(slots.size() == 5 && slots[2].type == nested && slots[3].type == nested && slots[4].type == nested, text);
    if (slots.size() == 5) {
      const auto address = in.ast.get<ast::Unary>(in.ast.get<ast::LocalVar>(slots[2].decl).init.id);
      const auto saved = in.ast.get<ast::StaticVar>(slots[3].decl);
      const auto cast = in.ast.get<ast::ImplicitConversion>(in.ast.get<ast::LocalVar>(slots[4].decl).init.id);
      check(address.op == ast::UnaryOp::address_of && address.info.type == nested &&
            in.ast.get<ast::LocalRef>(address.operand.id).local == 0 &&
            saved.init.id == ast::NodeId::none && in.values.is<ast::VNullptr>(saved.value) &&
            cast.conversion == ast::ConversionKind::pointer && cast.info.type == nested && cast.operand.at == 5, text);
      const auto call = in.ast.get<ast::Call>(returned_expression(in, use));
      const auto args = in.ast.children(call.args);
      check(call.function == read.declaration.entity && args.size() == 1 &&
            in.ast.get<ast::ImplicitConversion>(args[0].id).info.type == nested, text);
    }
    const auto size = returned_expression(in, *unit->functions[3].definition);
    check(in.ast.width(size) == 5 && in.ast.get<ast::Literal>(size).value ==
          ast::int_value(in, target, target.size_type, target.pointer_size), text);
  }

  auto deepest = integer;
  for (unsigned i = 0; i < 128; ++i) deepest = ast::pointer_to(in, deepest);
  for (const bool alias : {false, true}) {
    for (const bool overflow : {false, true}) {
      const auto stars = std::string(128u - unsigned(alias) + unsigned(overflow), '*');
      const auto code = std::format("void f(void) {{ {} {}p; }}", alias ? "typedef int *P; P" : "int", stars);
      const auto tokens = pp::preprocess(code, file);
      const auto result = analyze(tokens.region);
      if (overflow) {
        const auto* error = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
        check(tokens.diags.empty() && error &&
              has_return_problem(*error, c23::IntReturnBodyProblem::unsupported_local_declarator) &&
              tokens.region.site(error->token).offset == code.rfind('*'), code);
      } else {
        check(tokens.diags.empty() && result && result->functions.size() == 1 && result->functions[0].definition, code);
        if (!result || result->functions.size() != 1 || !result->functions[0].definition) continue;
        const auto slots = in.seqs.elements(result->functions[0].definition->body.locals);
        check(slots.size() == 1 && slots.front().type == deepest, code);
      }
    }
  }
  // The typedef contributes one star and adjustment contributes the last.
  for (const bool overflow : {false, true}) {
    const auto code = std::format("typedef int *P; int f(P {}p[]);", std::string(overflow ? 127 : 126, '*'));
    const auto tokens = pp::preprocess(code, file);
    const auto result = analyze(tokens.region);
    if (overflow) {
      const auto* error = result ? nullptr : std::get_if<c23::PrototypeError>(&result.error().failure);
      check(tokens.diags.empty() && error &&
            error->problem == c23::PrototypeProblem::unsupported_parameter_declarator &&
            tokens.region.site(result.error().at.offset).offset == code.find('['), code);
    } else {
      const auto type = ast::function_type(in, integer, std::array{deepest}, {.linkage = ast::LangLinkage::c});
      check(tokens.diags.empty() && result && result->functions.size() == 1 &&
            result->functions.front().declaration.type == type, code);
    }
  }
}

// N3096 §§6.2.1–2 and 6.7. A block extern retains the visible
// declaration's linkage and entity without allocating a local object.
void block_extern_objects() {
  constexpr auto file = "/c23-unit/block-extern.c";
  constexpr ast::ItemId item{1};
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
  };
  constexpr std::string_view text =
      "static int hidden; extern int shared, *link; int f(void) { "
      "extern int hidden, shared, *link; extern int hidden; "
      "{ extern int hidden; int shared = hidden; shared++; } return hidden + shared; } "
      "int *g(void) { extern int *link; for (extern int shared; shared; ) break; return link; }";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->objects.size() == 3 && unit->functions.size() == 2 &&
        unit->functions[0].definition && unit->functions[1].definition, text);
  if (unit && unit->objects.size() == 3 && unit->functions.size() == 2 &&
      unit->functions[0].definition && unit->functions[1].definition) {
    const auto& fn = *unit->functions[0].definition;
    const auto& other = *unit->functions[1].definition;
    const auto& hidden = unit->objects[0];
    check(hidden.linkage == ast::Linkage::internal && hidden.first_tentative == hidden.first_token &&
          unit->objects[1].linkage == ast::Linkage::external && !unit->objects[1].first_tentative &&
          unit->objects[2].linkage == ast::Linkage::external && !unit->objects[2].first_tentative, text);
    const auto check_read = [&](ast::NodeId id, unsigned index) {
      const auto read = in.ast.get<ast::ImplicitConversion>(id);
      const auto ref = in.ast.get<ast::DeclRef>(read.operand.id);
      check(read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
            ref.entity == unit->objects[index].entity && ref.info.type == unit->objects[index].type, text);
    };
    const auto slots = in.seqs.elements(fn.body.locals);
    check(slots.size() == 1 && fn.static_locals.empty() && in.seqs.elements(other.body.locals).empty(), text);
    if (slots.size() == 1) check_read(in.ast.get<ast::LocalVar>(slots.front().decl).init.id, 0);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    const auto declaration = [&](ast::Child stmt, ast::u32 parent, ast::u32 width, std::size_t offset) {
      check(in.ast.is<ast::DeclStmt>(stmt.id) && in.ast.children(in.ast.get<ast::DeclStmt>(stmt.id).decls).empty() &&
            in.ast.width(stmt.id) == width && input.region.site(parent + stmt.at).offset == offset, text);
    };
    check(stmts.size() == 4, text);
    if (stmts.size() == 4) {
      declaration(stmts[0], fn.begin, 9, text.find("extern int hidden,"));
      declaration(stmts[1], fn.begin, 4, text.find("extern int hidden;"));
      const auto inner = in.ast.children(in.ast.get<ast::Compound>(stmts[2].id).stmts);
      check(inner.size() == 3, text);
      if (inner.size() == 3) {
        declaration(inner[0], fn.begin + stmts[2].at, 4, text.rfind("extern int hidden;"));
        const auto discard = in.ast.get<ast::ImplicitConversion>(in.ast.get<ast::ExprStmt>(inner[2].id).expr.id);
        const auto update = in.ast.get<ast::Unary>(discard.operand.id);
        check(in.ast.get<ast::LocalRef>(update.operand.id).local == 0, "the nested automatic hides the extern");
      }
    }
    const auto sum = in.ast.get<ast::Binary>(returned_expression(in, fn));
    check_read(sum.lhs.id, 0);
    check_read(sum.rhs.id, 1);
    const auto body = in.ast.children(in.ast.get<ast::Compound>(other.body.tree).stmts);
    check(body.size() == 3, text);
    if (body.size() == 3) {
      const auto loop = in.ast.get<ast::For>(body[1].id);
      declaration(loop.init, other.begin + body[1].at, 4, text.find("extern int shared;"));
      const auto test = in.ast.get<ast::ImplicitConversion>(loop.condition.id);
      check(test.conversion == ast::ConversionKind::boolean, text);
      check_read(test.operand.id, 1);
    }
    check_read(returned_expression(in, other), 2);
  }

  // N3096 §§6.2.1, 6.2.2/4, 6.2.7, 6.7.1 and 6.9.2. The name
  // leaves scope, but subsequent declarations share the external entity.
  constexpr std::string_view first =
      "int read(void) { extern int value, *link; extern int value; return value; } "
      "int *fetch(void) { extern int *link; return link; } "
      "int *address(void) { extern int value; static int *saved = &value; return saved; } "
      "int value = 7, *link; int again(void) { return value; }";
  const auto source = pp::preprocess(first, file);
  const auto declarations = analyze(source.region);
  check(source.diags.empty() && declarations && declarations->objects.size() == 2 &&
        declarations->functions.size() == 4, first);
  if (declarations && declarations->objects.size() == 2 && declarations->functions.size() == 4) {
    const auto& value = declarations->objects[0];
    const auto& link = declarations->objects[1];
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    check(value.type == integer && value.linkage == ast::Linkage::external && !value.first_tentative &&
          source.region.site(value.first_token).offset == first.find("value") && value.initializer &&
          source.region.site(value.initializer->definition_token).offset == first.find("value =") &&
          value.initializer->value == ast::int_value(in, target, integer, 7), first);
    check(link.type == ast::pointer_to(in, integer) && link.linkage == ast::Linkage::external &&
          source.region.site(link.first_token).offset == first.find("link") && !link.initializer &&
          link.first_tentative && source.region.site(*link.first_tentative).offset == first.rfind("link"), first);
    for (unsigned i : {0u, 1u, 3u}) {
      const auto& fn = declarations->functions[i].definition;
      check(fn && in.seqs.elements(fn->body.locals).empty() && fn->static_locals.empty(), first);
      if (!fn) continue;
      const auto read = in.ast.get<ast::ImplicitConversion>(returned_expression(in, *fn));
      const auto ref = in.ast.get<ast::DeclRef>(read.operand.id);
      const auto& object = i == 1 ? link : value;
      check(read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
            ref.entity == object.entity && ref.info.type == object.type, first);
    }
    const auto& fn = declarations->functions[2].definition;
    check(fn && fn->static_locals.size() == 1, first);
    if (fn) {
      const auto slots = in.seqs.elements(fn->body.locals);
      const auto base = in.intern_value(ast::VEntity{value.entity});
      const auto path = in.intern_seq(std::span<const ast::u32>{});
      check(slots.size() == 1 && slots[0].type == link.type &&
            in.ast.get<ast::StaticVar>(slots[0].decl).value == in.intern_value(ast::VLvalue{base, path, 0}), first);
    }
  }

  constexpr std::string_view only =
      "void f(void) { extern int x; } "
      "int *g(void) { { extern int *ptr; } { extern int *ptr; return ptr; } }";
  const auto external = pp::preprocess(only, file);
  const auto imports = analyze(external.region);
  check(external.diags.empty() && imports && imports->objects.size() == 2 && imports->functions.size() == 2 &&
        std::ranges::all_of(imports->objects, [](const auto& object) {
          return object.linkage == ast::Linkage::external && !object.first_tentative && !object.initializer;
        }) && std::ranges::all_of(imports->functions, [&](const auto& fn) {
          return fn.definition && in.seqs.elements(fn.definition->body.locals).empty() &&
                 fn.definition->static_locals.empty();
        }), only);

  // N3096 §§6.2.1–2, 6.2.7, 6.7.6.2 and 6.9.2. Array declarations
  // share the linked entity but introduce no local storage.
  constexpr std::string_view arrays =
      "typedef int Pair[2]; static int hidden[2]; "
      "int *first(void) { extern int hidden[1+1]; extern int hidden[]; return hidden; } "
      "int *second(void) { extern int later[2]; return later; } "
      "int *third(void) { extern Pair later; return later; } "
      "int later[2] = {3,4}; "
      "unsigned long bytes(void) { extern int later[]; return sizeof later; }";
  const auto array_input = pp::preprocess(arrays, file);
  const auto linked = analyze(array_input.region);
  check(array_input.diags.empty() && linked && linked->objects.size() == 2 && linked->functions.size() == 4, arrays);
  if (linked && linked->objects.size() == 2 && linked->functions.size() == 4) {
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto pair = ast::array_of(in, target, integer, ast::int_value(in, target, target.size_type, 2));
    const auto& hidden = linked->objects[0];
    const auto& later = linked->objects[1];
    check(hidden.type == pair && hidden.linkage == ast::Linkage::internal &&
          hidden.first_tentative == hidden.first_token && later.type == pair &&
          later.linkage == ast::Linkage::external && later.entity != hidden.entity &&
          later.first_bound == later.first_token && !later.first_tentative && later.initializer &&
          array_input.region.site(later.first_token).offset == arrays.find("later[2]") &&
          array_input.region.site(later.initializer->definition_token).offset == arrays.find("later[2] ="), arrays);
    for (unsigned i = 0; i < linked->functions.size(); ++i) {
      const auto& fn = linked->functions[i].definition;
      check(fn && in.seqs.elements(fn->body.locals).empty() && fn->static_locals.empty(), arrays);
      if (!fn) continue;
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn->body.tree).stmts);
      check(!stmts.empty() && in.ast.is<ast::DeclStmt>(stmts.front().id) &&
            in.ast.children(in.ast.get<ast::DeclStmt>(stmts.front().id).decls).empty(), arrays);
      const auto id = returned_expression(in, *fn);
      if (i == 3) {
        check(in.ast.is<ast::Literal>(id) &&
              in.ast.get<ast::Literal>(id).value == ast::int_value(in, target, target.size_type, 8), arrays);
        continue;
      }
      const auto decay = in.ast.get<ast::ImplicitConversion>(id);
      const auto ref = in.ast.get<ast::DeclRef>(decay.operand.id);
      check(decay.conversion == ast::ConversionKind::array_to_pointer &&
            decay.info.type == ast::pointer_to(in, integer) && in.canonical(ref.info.type) == pair &&
            ref.entity == (i == 0 ? hidden.entity : later.entity), arrays);
    }
  }

  constexpr std::string_view rows =
      "int m[3][2]; unsigned long probe(void) { "
      "extern int m[][2]; extern int imported[4097]; return sizeof m; }";
  const auto row_input = pp::preprocess(rows, file);
  const auto matrix = analyze(row_input.region);
  check(row_input.diags.empty() && matrix && matrix->objects.size() == 2 &&
        !matrix->objects[1].first_tentative && !matrix->objects[1].initializer &&
        matrix->functions.size() == 1 && matrix->functions.front().definition, rows);
  if (matrix && matrix->functions.size() == 1 && matrix->functions.front().definition) {
    const auto& fn = *matrix->functions.front().definition;
    const auto size = returned_expression(in, fn);
    check(in.seqs.elements(fn.body.locals).empty() && in.ast.is<ast::Literal>(size) &&
          in.ast.get<ast::Literal>(size).value == ast::int_value(in, target, target.size_type, 24), rows);
  }

  using enum c23::IntReturnBodyProblem;
  const auto reject = [&](std::string_view code, std::string_view marker, auto reason) {
    const auto tokens = pp::preprocess(code, file);
    const auto result = analyze(tokens.region);
    const auto* error = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
    check(tokens.diags.empty() && error && has_return_problem(*error, reason) && result.error().at.item == item &&
          tokens.region.site(result.error().at.offset).offset == code.rfind(marker), code);
  };
  for (const auto code : {"int x; void f(int x) { extern int x; }",
                          "int x; void f(void) { int x; extern int x; }",
                          "int x; void f(void) { extern int x; int x; }",
                          "int x; void f(void) { extern int x; typedef int x; }"})
    reject(code, "x;", duplicate_local_name);
  reject("void f(void) { extern int a[2]; extern int a[3]; }", "a[3]", unsupported_local_declarator);
  reject("int a[2]; void f(void) { extern const int a[2]; }", "a[2]", unsupported_local_declarator);
  reject("typedef int Pair[2]; int a[3]; void f(void) { extern Pair a; }", "a;", unsupported_local_declarator);
  reject("void f(void) { extern int a[2] = {1}; }", "=", unsupported_local_declarator);
  reject("void f(void) { extern int a[0]; }", "0]", unsupported_local_declarator);
  reject("void f(int n) { extern int a[n]; }", "n]", unsupported_local_declarator);
  reject("int f(void) { { extern int a[2]; } return a[0]; }", "a[0]", c23::IntExpressionProblem::unresolved_identifier);
  reject("void f(void) { extern int a[]; }", "[]", unsupported_local_declarator);
  reject("void f(void) { extern int a[2]; } void g(void) { extern int a[]; }", "[]", unsupported_local_declarator);
  reject("typedef int (*View)[2]; View p; void f(void) { extern int (*p)[3]; }", "p)[3]", unsupported_local_declarator);
  reject("typedef int Row[2]; Row *p; void f(void) { extern const int (*p)[2]; }", "p)[2]", unsupported_local_declarator);
  reject("int x; void f(void) { extern int x = 1; }", "=", unsupported_local_declarator);
  reject("int x; void f(void) { for (extern int x = 0; ; ) break; }", "=", unsupported_local_declarator);
  reject("int x; void f(void) { extern static int x; }", "static", unsupported_local_declarator);
  reject("int x; void f(void) { static extern int x; }", "extern", unsupported_local_declarator);
  reject("void f(void) { extern int x = 1; }", "=", unsupported_local_declarator);
  reject("void f(void) { extern int x; } void g(void) { extern long x; }", "x;", unsupported_local_declarator);
  for (const auto code : {"int f(void) { { extern int x; } return x; }",
                          "void f(void) { extern int x; } int g(void) { return x; }",
                          "int f(void) { for (extern int x; x; ) break; return x; }"})
    reject(code, "x;", c23::IntExpressionProblem::unresolved_identifier);
  // The subset still excludes hidden linked declarations and incompatible types.
  for (const auto code : {"void f(int x) { { extern int x; } }",
                          "int x; void f(int x) { { extern int x; } }",
                          "int x; void f(void) { int x; { extern int x; } }",
                          "int x; void f(void) { extern long x; }",
                          "int *x; void f(void) { extern const int *x; }"})
    reject(code, "x;", unsupported_local_declarator);
}

// N3096 §§6.8.5/2, 6.8.5.3 and N3220 §§6.8.6.1/2, 6.8.6.4.
// The declaration covers the remaining clauses and body of its own loop.
void for_storage_declarations() {
  constexpr auto file = "/c23-unit/for-storage.c";
  constexpr std::string_view text =
      "typedef long T; int f(int n) { for (static int n = 2; n; --n) ; "
      "for (typedef unsigned short T; sizeof(T); (void)sizeof(T)) { T inner = 0; break; } "
      "T outer = 0; return n; }";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto input = pp::preprocess(text, file);
  const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                  ast::ItemId{1}, input.region, &arena);
  check(input.diags.empty() && unit && unit->functions.size() == 1 && unit->functions.front().definition, text);
  if (!unit || unit->functions.size() != 1 || !unit->functions.front().definition) return;
  const auto& fn = *unit->functions.front().definition;
  const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
  const auto slots = in.seqs.elements(fn.body.locals);
  check(stmts.size() == 4 && slots.size() == 4 && fn.static_locals.size() == 1, text);
  if (stmts.size() != 4 || slots.size() != 4 || fn.static_locals.size() != 1) return;
  const auto first = in.ast.get<ast::For>(stmts[0].id);
  const auto second = in.ast.get<ast::For>(stmts[1].id);
  const auto decls = in.ast.children(in.ast.get<ast::DeclStmt>(first.init.id).decls);
  const auto [index, token] = fn.static_locals.front();
  check(decls.size() == 1 && index == 1 && decls.front().id == slots[1].decl &&
        in.ast.width(first.init.id) == 6 && input.region.site(token).offset == text.find("n = 2") &&
        input.region.site(fn.begin + stmts[0].at + first.init.at).offset == text.find("static int"), text);
  const auto var = in.ast.get<ast::StaticVar>(slots[1].decl);
  check(var.local == 1 && slots[1].entity != ast::EntityId::none && var.init.id == ast::NodeId::none &&
        var.value == ast::int_value(in, target, ast::Builtin::int_, 2), text);
  const auto read = [&](ast::NodeId id) {
    return in.ast.get<ast::LocalRef>(in.ast.get<ast::ImplicitConversion>(id).operand.id).local;
  };
  const auto test = in.ast.get<ast::ImplicitConversion>(first.condition.id);
  const auto step = in.ast.get<ast::Unary>(in.ast.get<ast::ImplicitConversion>(first.increment.id).operand.id);
  check(read(test.operand.id) == 1 && step.op == ast::UnaryOp::pre_dec &&
        in.ast.get<ast::LocalRef>(step.operand.id).local == 1 && read(returned_expression(in, fn)) == 0,
        "the static shadows the parameter until the loop exits");

  check(in.ast.children(in.ast.get<ast::DeclStmt>(second.init.id).decls).empty() &&
        in.ast.width(second.init.id) == 5 &&
        input.region.site(fn.begin + stmts[1].at + second.init.at).offset == text.find("typedef unsigned"), text);
  const auto condition = in.ast.get<ast::ImplicitConversion>(second.condition.id);
  const auto increment = in.ast.get<ast::ImplicitConversion>(second.increment.id);
  check(condition.conversion == ast::ConversionKind::boolean && increment.conversion == ast::ConversionKind::to_void &&
        condition.operand.id == increment.operand.id &&
        in.ast.get<ast::Literal>(condition.operand.id).value == ast::int_value(in, target, target.size_type, 2) &&
        slots[2].type == ast::builtin(in, ast::Builtin::unsigned_short) &&
        slots[3].type == ast::builtin(in, ast::Builtin::long_),
        "the typedef changes both sizeof operands and the body declaration without leaking past the loop");
}

// #3882. N3096 §§6.3.2.1, 6.3.2.3/3 and 6.5.9/2–6.
// The common comparison is boolean. C exposes an int result, and the
// null operand converts to the precise type read from the second slot.
void record_null_comparisons(const ast::Target& target) {
  constexpr auto path = "/c23-unit/record-null.c";
  constexpr ast::ItemId item{1};
  HeaderHost host;
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    for (const auto& [prefix, formal] : std::array{
             std::pair{"struct Node;", "const struct Node *const"},
             std::pair{"typedef struct Node { int value; } Node;", "const Node *const"},
             std::pair{"typedef const struct Node *Link;", "Link const"}}) {
      for (const bool left : {false, true}) {
        for (const bool keyword : {false, true}) {
          const auto null = keyword ? "(nullptr)" : "(0UL)";
          const auto text = std::format("{} int check(int key, {} slot) {{ return {} {} {}; }}",
                                        prefix, formal, left ? null : "slot", keyword ? "==" : "!=", left ? "slot" : null);
          const auto input = pp::preprocess(session, text, path);
          const auto unit = c23::analyze_translation_unit(in, target, mode, ast::seed(path), item, input.region, &arena);
          if (!input.diags.empty() || !unit || unit->records.empty() || unit->functions.size() != 1 ||
              !unit->functions.front().definition) {
            check(false, text);
            continue;
          }
          const auto& fn = *unit->functions.front().definition;
          const auto pointer = ast::pointer_to(in, in.qualified(unit->records.front().type, ast::Cv::const_));
          const auto result = in.ast.get<ast::ImplicitConversion>(returned_expression(in, fn));
          const auto compare = in.ast.get<ast::Binary>(result.operand.id);
          const auto read = in.ast.get<ast::ImplicitConversion>((left ? compare.rhs : compare.lhs).id);
          const auto slot = in.ast.get<ast::LocalRef>(read.operand.id);
          const auto converted = in.ast.get<ast::ImplicitConversion>((left ? compare.lhs : compare.rhs).id);
          check(result.conversion == ast::ConversionKind::integral && result.info.type == ast::builtin(in, ast::Builtin::int_) &&
                compare.info.type == ast::builtin(in, ast::Builtin::bool_) &&
                compare.op == (keyword ? ast::BinaryOp::eq : ast::BinaryOp::ne) &&
                compare.lhs.at == 0 && compare.rhs.at == (left ? 4u : 2u) && in.ast.width(result.operand.id) == 5 &&
                slot.local == 1 && in.canonical(slot.info.type) == ast::with_cv(pointer, ast::Cv::const_) &&
                read.conversion == ast::ConversionKind::lvalue_to_rvalue && in.canonical(read.info.type) == pointer &&
                converted.conversion == ast::ConversionKind::null_pointer && in.canonical(converted.info.type) == pointer &&
                in.ast.is<ast::Paren>(converted.operand.id), text);
        }
      }
    }

    // #4023 and #4028. N3096 §§6.3.1.2, 6.3.2.1, 6.5.2.3 and 6.5.3.3.
    // Keep the direct typedef spelling of the original 79046cbef regression.
    constexpr std::string_view callback_guard_source =
        "typedef int (*Compare)(int);\n"
        "typedef struct Table { int marker; Compare callback; } Table;\n"
        "int guarded(const Table *table) { if (!table->callback) return 1; return 0; }\n";
    const auto callback_guard_input = pp::preprocess(session, callback_guard_source, "/c23-unit/callback-guard.c");
    const auto callback_guard_unit = c23::analyze_translation_unit(
        in, target, mode, ast::seed("/c23-unit/callback-guard.c"), item, callback_guard_input.region, &arena);
    check(callback_guard_input.diags.empty() && callback_guard_unit && callback_guard_unit->functions.size() == 1 &&
          callback_guard_unit->functions.front().definition && callback_guard_unit->record_parameter_typedefs.size() == 1,
          "logical negation can guard a function pointer member");
    if (callback_guard_unit && callback_guard_unit->functions.size() == 1 && callback_guard_unit->functions.front().definition) {
      const auto& definition = *callback_guard_unit->functions.front().definition;
      const auto& tree = in.ast;
      const auto statements = tree.children(tree.get<ast::Compound>(definition.body.tree).stmts);
      check(statements.size() == 2 && tree.is<ast::If>(statements.front().id), "retain the callback guard and fallthrough");
      if (statements.size() == 2 && tree.is<ast::If>(statements.front().id)) {
        const auto guarded = tree.get<ast::If>(statements.front().id);
        const auto bool_type = ast::builtin(in, ast::Builtin::bool_);
        const auto int_type = ast::builtin(in, ast::Builtin::int_);
        const auto convert = [&](ast::NodeId id, ast::ConversionKind kind, ast::QualType type) {
          if (id == ast::NodeId::none || !tree.is<ast::ImplicitConversion>(id)) return ast::NodeId::none;
          const auto node = tree.get<ast::ImplicitConversion>(id);
          return node.conversion == kind && node.info.type == type ? node.operand.id : ast::NodeId::none;
        };
        const auto result = convert(guarded.condition.id, ast::ConversionKind::boolean, bool_type);
        const auto expression = convert(result, ast::ConversionKind::integral, int_type);
        check(expression != ast::NodeId::none && tree.is<ast::Unary>(expression),
              "the callback negation produces an int result before condition conversion");
        if (expression != ast::NodeId::none && tree.is<ast::Unary>(expression)) {
          const auto negate = tree.get<ast::Unary>(expression);
          const auto read_id = convert(negate.operand.id, ast::ConversionKind::boolean, bool_type);
          check(negate.op == ast::UnaryOp::not_ && read_id != ast::NodeId::none && tree.is<ast::ImplicitConversion>(read_id),
                "test the read callback pointer as a Boolean before negating it");
          if (read_id != ast::NodeId::none && tree.is<ast::ImplicitConversion>(read_id)) {
            const auto read = tree.get<ast::ImplicitConversion>(read_id);
            check(read.conversion == ast::ConversionKind::lvalue_to_rvalue && ast::is_pointer(in, read.info.type) &&
                  ast::cv_of(read.info.type) == ast::Cv::none && tree.is<ast::Member>(read.operand.id),
                  "read the function pointer member value with its own top-level qualification removed");
            if (tree.is<ast::Member>(read.operand.id)) {
              const auto member = tree.get<ast::Member>(read.operand.id);
              check(member.arrow && member.field == 1 && member.info.category == ast::ValueCategory::lvalue &&
                    ast::cv_of(in.canonical(member.info.type)) == ast::Cv::const_ &&
                    ast::without_cv(in.canonical(member.info.type)) == in.canonical(read.info.type),
                    "the member remains an lvalue whose const qualification comes from the record pointee");
            }
          }
        }
      }
    }
  }
}

// #3650, N3096 §§6.2.1/4,7, 6.2.3, 6.2.7, 6.7.6.1–3 and 6.7.8.
// Adapt c863b216e to distinct tag and alias anchors.
void record_typedef_parameters(const ast::Target& target) {
  ast::Interners in;
  HeaderHost host;
  constexpr auto path = "/c23-unit/record-typedef-parameters.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view source =
      "typedef struct Handle Alias;\n"
      "#define REC Alias\n"
      "int inspect(const Alias *const input);\n"
      "int inspect(struct Handle const *);\n"
      "int observe(REC volatile *);\n"
      "typedef int (*Callback)(Alias *value);\n"
      "typedef int (*Callback)(struct Handle *);\n"
      "int subscribe(Callback callback);\n"
      "int hide(int Alias, struct Handle *);\n"
      "typedef struct Complete { int member; } Ready;\n"
      "int finished(Ready *);\n";

  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, ast::seed(path), item, region, &arena);
    };
    const auto input = pp::preprocess(session, source, path);
    const auto parsed = analyze(input.region);
    check(input.diags.empty() && parsed && parsed->functions.size() == 6 && parsed->records.size() == 3 &&
          parsed->record_parameter_typedefs.size() == 4,
          "resolve named record aliases in direct parameters and in one grouped callback prototype");
    if (parsed && parsed->functions.size() == 6 && parsed->records.size() == 3 &&
        parsed->record_parameter_typedefs.size() == 4) {
      const auto& functions = parsed->functions;
      const auto& alias = parsed->records[1];
      const auto nominal = parsed->records.front().type;
      const auto formal = [&](const c23::FileScopeFunction& function) {
        const auto signature = in.types.get<ast::TFunction>(function.declaration.type);
        const auto parameters = in.seqs.elements(signature.params);
        return parameters.size() == 1 ? parameters.front() : ast::QualType{};
      };
      const auto expected_const_pointer = ast::pointer_to(in, in.qualified(nominal, ast::Cv::const_));
      check(functions[0].declaration.type == functions[1].declaration.type &&
            functions[0].group.identity == functions[1].group.identity && formal(functions[0]) == expected_const_pointer &&
            functions[0].written_parameters.size() == 1 &&
            ast::cv_of(functions[0].written_parameters.front().object_type) == ast::Cv::const_ &&
            formal(functions[2]) == ast::pointer_to(in, in.qualified(nominal, ast::Cv::volatile_)) &&
            formal(functions[5]) == ast::pointer_to(in, parsed->records.back().type),
            "remove only top-level pointer CV from the common type and retain the original nominal pointee");
      const auto callback = formal(functions[3]);
      if (ast::is_pointer(in, callback) && ast::is_function(in, ast::pointee_of(in, callback))) {
        const auto callback_function = in.types.get<ast::TFunction>(ast::pointee_of(in, callback));
        const auto parameters = in.seqs.elements(callback_function.params);
        check(callback_function.linkage == ast::LangLinkage::c && parameters.size() == 1 &&
              parameters.front() == ast::pointer_to(in, nominal),
              "agree with the raw tag spelling and keep C language linkage in the grouped signature");
      } else {
        check(false, "preserve the grouped function pointer in the outer declaration");
      }
      const auto& uses = parsed->record_parameter_typedefs;
      const auto& region = input.region;
      const auto& written = functions[0].written_parameters;
      check(written.size() == 1 && written.front().record_typedef &&
            written.front().record_typedef->use_token == uses[0].use_token &&
            written.front().record_typedef->declaration_token == alias.alias_token &&
            functions[1].written_parameters.size() == 1 && !functions[1].written_parameters.front().record_typedef &&
            region.site(alias.alias_token).offset == source.find("Alias") &&
            region.site(parsed->records.back().alias_token).offset == source.find("Ready;"),
            "only the ordinary spelling links its written parameter to the declaring alias");
      check(alias.alias != ast::EntityId::none && alias.type == nominal && uses[0].declaration_token == alias.alias_token &&
            uses[1].declaration_token == alias.alias_token && uses[2].declaration_token == alias.alias_token &&
            parsed->records.back().alias != ast::EntityId::none &&
            uses[3].declaration_token == parsed->records.back().alias_token &&
            region.site(uses[0].use_token).offset == source.find("Alias *const") &&
            region.site(uses[1].use_token).offset == source.find("REC volatile") &&
            region.locs[uses[1].use_token].expansion != 0 &&
            region.site(uses[2].use_token).offset == source.find("Alias *value") &&
            region.site(uses[3].use_token).offset == source.find("Ready *"),
            "preserve direct, macro-expanded, callback, and complete typedef source occurrences separately from tags");
    }

    constexpr std::string_view scoped =
        "typedef struct Port Port; typedef int (*Read)(int Port, struct Port *); "
        "int next(Port *); int next(struct Port *); int read(Read callback);";
    const auto tokens = pp::preprocess(session, scoped, path);
    const auto scope = analyze(tokens.region);
    check(tokens.diags.empty() && scope && scope->functions.size() == 3 &&
          scope->functions[0].declaration.type == scope->functions[1].declaration.type &&
          scope->record_parameter_typedefs.size() == 1 &&
          tokens.region.site(scope->record_parameter_typedefs[0].use_token).offset == scoped.find("Port *", scoped.find("next(")),
          "the callback formal hides only the ordinary alias and cannot escape its prototype scope");

    // A preformed pointer must not bypass the named-record restriction.
    constexpr std::string_view named_callback =
        "typedef struct Node { int id; } Node; typedef Node *Ref; "
        "typedef int (*Visit)(Ref); typedef int (*Visit)(Node *); int subscribe(Visit);";
    const auto named_input = pp::preprocess(session, named_callback, path);
    const auto named = analyze(named_input.region);
    check(named_input.diags.empty() && named && named->functions.size() == 1 &&
          named->record_parameter_typedefs.size() == 1 &&
          named_input.region.site(named->record_parameter_typedefs.front().use_token).offset ==
              named_callback.rfind("Node *"),
          "a preformed named pointer reconciles with the written record pointer in a callback typedef");
    constexpr std::string_view anonymous_callback =
        "typedef struct { int id; } Node; typedef Node *Ref; typedef int (*Visit)(Ref);";
    const auto anonymous_input = pp::preprocess(session, anonymous_callback, path);
    const auto anonymous = analyze(anonymous_input.region);
    const auto* failure = anonymous ? nullptr : std::get_if<c23::TranslationUnitProblem>(&anonymous.error().failure);
    check(anonymous_input.diags.empty() && failure && *failure == c23::TranslationUnitProblem::unsupported_typedef_declarator &&
          anonymous.error().at.item == item && !anonymous.error().previous &&
          anonymous_input.region.site(anonymous.error().at.offset).offset == anonymous_callback.find("Visit"),
          "a preformed tagless pointer is rejected at the grouped callback typedef name");

    using enum c23::PrototypeProblem;
    const auto reject = [&](std::string_view text, c23::PrototypeProblem reason,
                            std::size_t at, std::optional<std::size_t> prior = std::nullopt) {
      const auto input = pp::preprocess(session, text, path);
      const auto result = analyze(input.region);
      const auto* problem = result ? nullptr : std::get_if<c23::PrototypeError>(&result.error().failure);
      check(input.diags.empty() && problem && problem->problem == reason &&
            input.region.site(result.error().at.offset).offset == at &&
            result.error().previous.transform([&](ast::Loc loc) {
              return std::size_t(input.region.site(loc.offset).offset);
            }) == prior, text);
    };
    constexpr std::string_view hidden = "typedef struct H Alias; int f(int Alias, Alias *);";
    reject(hidden, unsupported_parameter_type, hidden.rfind("Alias"));
    constexpr std::string_view nested_hidden = "typedef struct H Alias; typedef int (*Fn)(int Alias, Alias *);";
    reject(nested_hidden, unsupported_parameter_type, nested_hidden.rfind("Alias"));
    constexpr std::string_view nested = "typedef struct H Alias; int f(int (*cb)(Alias *));";
    reject(nested, unsupported_callback_signature, nested.rfind("Alias"));
    constexpr std::string_view nested_pointer =
        "typedef struct Node Node; typedef Node *Ref; int f(int (*cb)(Ref));";
    reject(nested_pointer, unsupported_callback_signature, nested_pointer.rfind("Ref"));
    constexpr std::string_view by_value = "typedef struct H { int x; } Alias; int f(Alias value);";
    reject(by_value, unsupported_parameter_declarator, by_value.rfind("value"), by_value.find("Alias"));
    // #4028. N3096 §§6.2.3, 6.2.7, 6.7 and 6.9.1. Adapt 076415622
    // to the existing #3656 forwarding body and typed argument conversion.
    constexpr std::string_view hidden_definition =
        "typedef struct H Alias; int f(int Alias, Alias *value) { return 0; }";
    reject(hidden_definition, unsupported_parameter_type, hidden_definition.rfind("Alias"));
    constexpr std::string_view extra_star = "typedef struct H Alias; int f(Alias **);";
    reject(extra_star, unsupported_parameter_declarator, extra_star.rfind('*'), extra_star.find("Alias"));
    constexpr std::string_view extra_star_definition = "typedef struct H Alias; int f(Alias **value) { return 0; }";
    reject(extra_star_definition, unsupported_parameter_declarator, extra_star_definition.rfind('*'),
           extra_star_definition.find("Alias"));
    constexpr std::string_view by_value_definition =
        "typedef struct H { int member; } Alias; int f(Alias value) { return 0; }";
    reject(by_value_definition, unsupported_parameter_declarator, by_value_definition.rfind("value"),
           by_value_definition.find("Alias"));
    constexpr std::string_view array = "typedef struct H Alias; int f(Alias *values[]);";
    reject(array, unsupported_parameter_declarator, array.find('['), array.find("Alias"));
    constexpr std::string_view body = "typedef struct H Alias; int f(Alias *value) { return 0; }";
    const auto incomplete = pp::preprocess(session, body, path);
    const auto incomplete_body = analyze(incomplete.region);
    check(incomplete.diags.empty() && incomplete_body && incomplete_body->functions.size() == 1 &&
          incomplete_body->functions.front().definition,
          "define a function with a direct pointer to a visible incomplete record typedef");

    constexpr std::string_view definition =
        "typedef struct Packet { int code; } Wire;\n"
        "typedef Wire Input;\n"
        "#define PARAM Input\n"
        "int receive(const struct Packet *);\n"
        "int transfer(const struct Packet *);\n"
        "int transfer(const PARAM *const incoming) { return receive(incoming); }\n";
    const auto defined_input = pp::preprocess(session, definition, path);
    const auto defined = analyze(defined_input.region);
    const bool complete = defined && defined->functions.size() == 3 && defined->records.size() == 2 &&
        defined->functions.back().definition && defined->record_parameter_typedefs.size() == 1;
    check(defined_input.diags.empty() && complete,
          "bind a one-star record typedef definition to its earlier tagged prototype");
    if (complete) {
      const auto& declaration = defined->functions[1];
      const auto& function = defined->functions.back();
      const auto& use = defined->record_parameter_typedefs.front();
      const auto& alias = defined->records.back();
      const auto pointee = in.qualified(defined->records.front().type, ast::Cv::const_);
      const auto pointer = ast::pointer_to(in, pointee);
      const auto signature = ast::function_type(in, ast::builtin(in, ast::Builtin::int_),
                                                std::array{pointer}, {.linkage = ast::LangLinkage::c});
      check(declaration.declaration.type == signature && function.declaration.type == signature &&
            declaration.group.identity == function.group.identity,
            "both declarations share the nominal const pointee and adjusted C signature");
      const auto locals = in.seqs.elements(function.definition->body.locals);
      check(locals.size() == 1 && in.canonical(locals.front().type) == ast::with_cv(pointer, ast::Cv::const_) &&
            in.names.spelling(locals.front().name) == "incoming",
            "retain the outer const on the written parameter object in the definition");
      const auto call = in.ast.get<ast::Call>(returned_expression(in, *function.definition));
      const auto args = in.ast.children(call.args);
      check(call.function == defined->functions.front().declaration.entity && args.size() == 1 &&
            in.ast.is<ast::ImplicitConversion>(args.front().id) &&
            in.canonical(in.ast.get<ast::ImplicitConversion>(args.front().id).info.type) == pointer,
            "forward the adjusted pointer through the same typed call as the raw-tag form");
      check(alias.alias != ast::EntityId::none && use.declaration_token == alias.alias_token &&
            defined_input.region.site(alias.alias_token).offset == definition.find("Input;") &&
            defined_input.region.site(use.use_token).offset == definition.find("PARAM *const") &&
            defined_input.region.locs[use.use_token].expansion != 0,
            "the macro-expanded formal names the written typedef at the use site");
    }
    constexpr std::string_view tagless = "typedef struct { int x; } Alias; int f(Alias *);";
    reject(tagless, unsupported_parameter_type, tagless.rfind("Alias"));
  }
}

// #3663. N3096 §6.7.6/1,6. Adapt c6bdc7300 to the active
// prototype parser, including grouped names after a record alias (#3662).
void grouped_prototype_names(const ast::Target& target, ast::Compatibility mode) {
  constexpr std::string_view grouped_source =
      "struct Store;\n"
      "typedef void *(*Memory)(void *context, void *block, unsigned long size);\n"
      "extern struct Store *(open_store)(Memory obtain, void *context) __attribute__((nothrow));\n"
      "extern struct Store *open_store(Memory acquire, void *context);\n"
      "extern void (close_store)(struct Store *store);\n";
  constexpr auto file = "/c23-unit/grouped-prototype.c";
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pp::Session session(host, config);
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, mode, ast::seed(file), ast::ItemId{1}, region, &arena);
  };
  const auto grouped_input = pp::preprocess(session, grouped_source, file);
  const auto grouped = analyze(grouped_input.region);
  check(grouped_input.diags.empty() && grouped && grouped->functions.size() == 3 && grouped->objects.empty(),
        "admit one grouped C function identifier with an already-supported direct signature");
  if (grouped && grouped->functions.size() == 3) {
    const auto& open = grouped->functions[0];
    const auto& plain = grouped->functions[1];
    const auto& close = grouped->functions[2];
    const auto& region = grouped_input.region;
    const auto type = in.types.get<ast::TFunction>(open.declaration.type);
    check(open.declaration.type == plain.declaration.type && open.declaration.entity == plain.declaration.entity &&
          open.group.first.at == plain.group.first.at && open.gnu_nothrow_tokens.size() == 1 &&
          open.declaration.linkage == ast::Linkage::external && open.end == plain.begin && plain.end == close.begin &&
          !open.definition && !close.definition && type.linkage == ast::LangLinkage::c &&
          region.site(open.group.first.at.offset).offset == grouped_source.find("open_store") &&
          region.site(close.group.first.at.offset).offset == grouped_source.find("close_store") &&
          region.tokens[open.end - 1].kind == lex::Tk::semi && region.tokens[close.end - 1].kind == lex::Tk::semi,
          "publish the same C signature and identifier site as the ungrouped declaration");
  }

  constexpr std::string_view aliases =
      "typedef struct Tag T; T *(give)(void); struct Tag *give(void);\n"
      "int (value); int (fn)(void);\n"
      "int (visit)(int (*cb)(void *), void *context);\n"
      "typedef int (*Action)(void *); int visit(Action, void *);\n";
  const auto input = pp::preprocess(session, aliases, file);
  const auto unit = analyze(input.region);
  if (!input.diags.empty() || !unit || unit->functions.size() != 5 || unit->objects.size() != 1) {
    check(false, aliases);
    return;
  }
  const auto& f = unit->functions;
  check(f[0].return_record_typedef && f[1].return_struct_tag && f[0].declaration.type == f[1].declaration.type &&
        f[0].group.identity == f[1].group.identity &&
        input.region.site(f[0].group.first.at.offset).offset == aliases.find("give") &&
        input.region.site(f[0].return_record_typedef->use_token).offset == aliases.find("T *"),
        "a grouped name does not move the alias occurrence or change the raw-tag signature");
  check(input.region.site(unit->objects.front().first_token).offset == aliases.find("value") &&
        input.region.site(f[2].group.first.at.offset).offset == aliases.find("fn") &&
        f[3].declaration.type == f[4].declaration.type && f[3].group.identity == f[4].group.identity &&
        f[3].written_parameters.size() == 2 && f[3].written_parameters[0].callback,
        "the prototype suffix distinguishes grouped functions from objects and preserves nested callbacks");
}

// #3657 and #3805. GNU Common Function Attributes, pure and const.
// Adapt 5fcbe0cd6 and 7b4e6d9c1. The trailing GNU syntax is separate
// from the N3096 §6.7.12 standard attribute syntax.
void gnu_pure_prototypes() {
  using enum c23::TranslationUnitProblem;
  constexpr auto path = "/c23-unit/gnu-pure.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view source =
      "#define READ_CONTRACT __attribute__((__nothrow__, __pure__(), __nonnull__(1)))\n"
      "int read_rating(const int *point) READ_CONTRACT;\n"
      "int read_rating(const int *point);\n"
      "int read_rating(const int *point) { return *point; }\n"
      "void *lookup(void) __attribute__((pure));\n";
  const auto& target = ast::x86_64_linux;
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    ast::Interners in;
    HeaderHost host;
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &target;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, ast::seed(path), item, region, &arena);
    };
    const auto input = pp::preprocess(session, source, path);
    const auto parsed = analyze(input.region);
    check(input.diags.empty() && parsed && parsed->functions.size() == 4,
          "read the Lua-style trailing GNU attribute list and plain redeclarations");
    if (parsed && parsed->functions.size() == 4) {
      const auto& functions = parsed->functions;
      const auto& first = functions[0].declaration;
      const auto& plain = functions[1].declaration;
      const auto& definition = functions[2].declaration;
      const auto attributes = in.seqs.elements(first.attributes);
      const auto bare = in.seqs.elements(functions[3].declaration.attributes);
      check(functions[0].gnu_pure_tokens.size() == 1 && functions[1].gnu_pure_tokens.empty() &&
            input.region.site(functions[0].gnu_pure_tokens.front()).offset == source.rfind("READ_CONTRACT") &&
            input.region.locs[functions[0].gnu_pure_tokens.front()].offset == source.find("__pure__") &&
            attributes.size() == 3 && bare.size() == 1 && first.type == plain.type &&
            first.type == definition.type && first.entity == plain.entity && first.entity == definition.entity &&
            first.flags == plain.flags && in.seqs.size(plain.attributes) == 0 &&
            in.seqs.size(definition.attributes) == 0 && functions[2].definition,
            "preserve only the written declaration facts and use the same C type, linkage and definition");
      if (attributes.size() == 3 && bare.size() == 1) {
        const auto attribute = in.ast.get<ast::Attribute>(attributes[1]);
        const auto raw = in.ast.get<ast::Attribute>(bare.front());
        check(in.names.spelling(in.ast.get<ast::Attribute>(attributes[0]).name) == "__nothrow__" &&
              in.names.spelling(in.ast.get<ast::Attribute>(attributes[2]).name) == "__nonnull__" &&
              in.names.spelling(attribute.scope) == "gnu" && in.names.spelling(attribute.name) == "__pure__" &&
              in.ast.width(attributes[1]) == 3 && in.ast.children(attribute.args).empty() &&
              in.names.spelling(raw.scope) == "gnu" && in.names.spelling(raw.name) == "pure" &&
              in.ast.width(bare.front()) == 1 && in.ast.children(raw.args).empty(),
              "retain written GNU names and optionally empty parentheses in the shared attribute representation");
      }
    }
    const auto reject = [&](std::string_view text, c23::TranslationUnitProblem reason, std::size_t at) {
      const auto input = pp::preprocess(session, text, path);
      const auto rejected = analyze(input.region);
      const auto* problem = rejected ? nullptr : std::get_if<c23::TranslationUnitProblem>(&rejected.error().failure);
      check(input.diags.empty() && problem && *problem == reason && rejected.error().at.item == item &&
            input.region.site(rejected.error().at.offset).offset == at && !rejected.error().previous, text);
    };
    constexpr std::string_view arguments = "int f(int) __attribute__((pure(1)));";
    reject(arguments, gnu_pure_arguments, arguments.find('1'));
    constexpr std::string_view scoped = "int f(int) __attribute__((gnu::pure));";
    reject(scoped, invalid_gnu_function_attribute, scoped.find("::"));
    constexpr std::string_view missing = "int f(int) __attribute__((pure();";
    reject(missing, invalid_gnu_function_attribute, missing.find(';'));
    constexpr std::string_view void_result = "typedef void Nothing; Nothing f(void) __attribute__((pure));";
    reject(void_result, unsupported_gnu_pure_void_return, void_result.find("pure"));
    constexpr std::string_view on_definition = "int f(int n) __attribute__((pure)) { return n; }";
    reject(on_definition, unsupported_gnu_function_attribute_position, on_definition.find("__attribute__"));
    constexpr std::string_view after_definition = "int f(int n) { return n; } int f(int) __attribute__((pure));";
    reject(after_definition, unsupported_gnu_function_attribute_position, after_definition.find("__attribute__"));
    constexpr std::string_view unknown = "int f(int) __attribute__((pure, ycxx_unknown));";
    reject(unknown, unsupported_gnu_function_attribute, unknown.find("ycxx_unknown"));
  }
}

void gnu_const_prototypes() {
  using enum c23::TranslationUnitProblem;
  constexpr auto path = "/c23-unit/gnu-const.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view source =
      "#define CLASSIFIER_CONTRACT __const__\n"
      "extern int density(double sample) __attribute__((__nothrow__)) __attribute__((CLASSIFIER_CONTRACT()));\n"
      "extern int density(double sample);\n"
      "extern int survey_a(double sample) __attribute__((const));\n"
      "extern int survey_b(double sample) __attribute__((__const));\n"
      "extern int sample_quality(double sample) __attribute__((__pure__));\n"
      "extern int examine(const int *sample);\n";
  const auto& target = ast::x86_64_linux;
  for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    ast::Interners in;
    HeaderHost host;
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &target;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, ast::seed(path), item, region, &arena);
    };
    const auto input = pp::preprocess(session, source, path);
    const auto parsed = analyze(input.region);
    check(input.diags.empty() && parsed && parsed->functions.size() == 6,
          "accept all three GNU const spellings, a plain redeclaration, and ordinary const and pure controls");
    if (parsed && parsed->functions.size() == 6) {
      const auto& functions = parsed->functions;
      const auto& density = functions[0].declaration;
      const auto& plain = functions[1].declaration;
      check(density.type == plain.type && density.flags == plain.flags && density.linkage == plain.linkage &&
            density.entity == plain.entity && in.seqs.size(plain.attributes) == 0 && functions[1].gnu_const_tokens.empty(),
            "the attribute does not alter the compatible C type, flags, linkage or entity");
      for (const auto index : {0u, 2u, 3u}) {
        const auto& function = functions[index];
        const auto attributes = in.seqs.elements(function.declaration.attributes);
        const bool macro = index == 0;
        const bool shape = attributes.size() == (macro ? 2 : 1) && function.gnu_const_tokens.size() == 1;
        check(shape, "retain just the written GNU const occurrence and its neighbors");
        if (!shape) continue;
        const auto node = attributes.back();
        const auto attribute = in.ast.get<ast::Attribute>(node);
        const auto token = function.gnu_const_tokens.front();
        check(in.names.spelling(attribute.scope) == "gnu" && in.names.spelling(attribute.name) == "const" &&
              in.ast.width(node) == (macro ? 3 : 1) && in.ast.children(attribute.args).empty() &&
              input.region.tokens[token].kind == lex::Tk::kw_const,
              "retain the canonical GNU const name, token width and empty argument list");
        if (macro) {
          check(in.names.spelling(in.ast.get<ast::Attribute>(attributes.front()).name) == "__nothrow__" &&
                input.region.locs[token].offset == source.find("__const__") &&
                input.region.site(token).offset == source.rfind("CLASSIFIER_CONTRACT"),
                "preserve the written nothrow neighbor and correct definition and expansion sites");
        } else {
          const auto spelling = index == 2 ? "((const" : "((__const";
          check(input.region.site(token).offset == source.find(spelling) + 2,
                "the normalized attribute points to its actual source spelling");
        }
      }
    }

    for (const auto& [text, reason, marker] : std::array{
             std::tuple{"int survey(int) __attribute__((__const__(5)));", gnu_const_arguments, "5"},
             std::tuple{"void survey(int) __attribute__((const));", unsupported_gnu_const_void_return, "const"},
             std::tuple{"int survey(int) __attribute__((volatile));", invalid_gnu_function_attribute, "volatile"},
             std::tuple{"int survey(int) __attribute__((gnu::const));", invalid_gnu_function_attribute, "::"},
             std::tuple{"int survey(int n) __attribute__((const)) { return n; }",
                        unsupported_gnu_function_attribute_position, "__attribute__"},
             std::tuple{"int survey(int n) { return n; } int survey(int) __attribute__((const));",
                        unsupported_gnu_function_attribute_position, "__attribute__"}}) {
      const auto text_view = std::string_view(text);
      const auto source = pp::preprocess(session, text_view, path);
      const auto rejected = analyze(source.region);
      const auto* problem = rejected ? nullptr : std::get_if<c23::TranslationUnitProblem>(&rejected.error().failure);
      check(source.diags.empty() && problem && *problem == reason && !rejected.error().previous &&
            source.region.site(rejected.error().at.offset).offset == text_view.find(marker), text_view);
    }
    for (const auto& [text, later, earlier] : std::array{
             std::tuple{"int survey(int) __attribute__((pure, const));", "const", "pure"},
             std::tuple{"int survey(int) __attribute__((const)); int survey(int); "
                        "int survey(int) __attribute__((pure));", "pure", "const"},
             std::tuple{"int survey(int) __attribute__((pure)); int survey(int) __attribute__((__const__));",
                        "__const__", "pure"}}) {
      const auto text_view = std::string_view(text);
      const auto input = pp::preprocess(session, text_view, path);
      const auto rejected = analyze(input.region);
      const auto* problem = rejected ? nullptr : std::get_if<c23::FunctionDeclarationError>(&rejected.error().failure);
      check(input.diags.empty() && problem && problem->problem == c23::FunctionDeclarationProblem::conflicting_gnu_purity &&
            rejected.error().previous && input.region.site(rejected.error().at.offset).offset == text_view.rfind(later) &&
            input.region.site(rejected.error().previous->offset).offset == text_view.find(earlier),
            "point to both sites when GNU const and pure appear on the same C function");
    }

    constexpr std::string_view siblings =
        "int left(int) __attribute__((pure)), right(int) __attribute__((__const__)); "
        "int left(int), right(int);";
    const auto mixed_input = pp::preprocess(session, siblings, path);
    const auto mixed = analyze(mixed_input.region);
    check(mixed_input.diags.empty() && mixed && mixed->functions.size() == 4 &&
          mixed->functions[0].gnu_pure_tokens.size() == 1 && mixed->functions[0].gnu_const_tokens.empty() &&
          mixed->functions[1].gnu_const_tokens.size() == 1 && mixed->functions[1].gnu_pure_tokens.empty() &&
          mixed->functions[0].group.identity == mixed->functions[2].group.identity &&
          mixed->functions[1].group.identity == mixed->functions[3].group.identity &&
          in.seqs.size(mixed->functions[2].declaration.attributes) == 0 &&
          in.seqs.size(mixed->functions[3].declaration.attributes) == 0,
          "a comma separates independent purity annotations without annotating later plain declarations");

    constexpr std::string_view incompatible =
        "extern int density(double sample) __attribute__((__const__));\nextern long density(double sample);";
    const auto prior = pp::preprocess(session, incompatible, path);
    const auto rejected = analyze(prior.region);
    const auto* problem = rejected ? nullptr : std::get_if<c23::FunctionDeclarationError>(&rejected.error().failure);
    check(prior.diags.empty() && problem && problem->problem == c23::FunctionDeclarationProblem::incompatible_type &&
          rejected.error().previous && prior.region.site(rejected.error().at.offset).offset == incompatible.rfind("density") &&
          prior.region.site(rejected.error().previous->offset).offset == incompatible.find("density"),
          "diagnose incompatible functions at both declaration names even when the first carries GNU const");
  }
}

// #3812. GNU Common Function Attributes and N3096 §§6.2.7 and 6.7.6.3.
void gnu_warn_unused_result_prototypes() {
  using enum c23::TranslationUnitProblem;
  constexpr auto file = "/c23-unit/gnu-unused-result.c";
  constexpr ast::ItemId item{1};
  // Independently authored reduction and spelling controls from cc6d91a1a.
  constexpr std::string_view pointers = R"c23(// Specialize the direct declaration path without system headers.
typedef __SIZE_TYPE__ Extent;
#define STABLE_CALL __attribute__((__nothrow__))
#define REPORT_RESULT __attribute__((__warn_unused_result__()))

extern void *resize_region(void *base, Extent length) STABLE_CALL REPORT_RESULT;
extern int rank_region(const int *items)
    __attribute__((warn_unused_result, __pure__));
extern void *resize_region(void *base, Extent length);
extern int rank_region(const int *items);
)c23";
  constexpr std::string_view scalars = R"c23(// GNU Common Function Attributes, warn_unused_result.
extern int read_delta(int index) __attribute__((warn_unused_result));
extern int read_height(int index) __attribute__((warn_unused_result()));
extern int read_offset(int index) __attribute__((__warn_unused_result__));
extern int read_span(int index) __attribute__((__warn_unused_result__()));
)c23";
  constexpr std::string_view consumed = R"c23(// WG14 N3096 6.2.7 and 6.7.6.3 govern the underlying C declarations.
extern int read_measure(int key);
extern int read_measure(int key) __attribute__((warn_unused_result()));
extern int read_measure(int key);

int retain_measure(int key)
{
    return read_measure(key);
}
)c23";
  constexpr std::string_view integer_argument = R"c23(// Both pinned GNU-compatible peers reject this nonempty GNU attribute argument.
extern int inspect_measure(int key)
    __attribute__((__warn_unused_result__(42))); //! error
)c23";
  constexpr std::string_view string_argument = R"c23(// This message extension is accepted by the pinned Clang but rejected by GCC.
extern int reserve_ticket(int category)
    __attribute__((warn_unused_result("read the returned ticket")));
)c23";
  constexpr std::string_view void_result = R"c23(extern void reset_region(int key) __attribute__((warn_unused_result));
)c23";
  constexpr std::string_view prefix_definition = R"c23(__attribute__((__warn_unused_result__))
int current_measure(int key)
{
    return key;
}
)c23";
  constexpr std::string_view late_declaration = R"c23(int initial_measure(int key)
{
    return key;
}

extern int initial_measure(int key) __attribute__((warn_unused_result));

void discard_after_definition(int key)
{
    initial_measure(key);
}
)c23";
  const auto& target = ast::x86_64_linux;
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    ast::Interners in;
    HeaderHost host;
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &target;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, ast::seed(file), item, region, &arena);
    };
    const auto input = pp::preprocess(session, pointers, file);
    const auto parsed = analyze(input.region);
    check(input.diags.empty() && parsed && parsed->functions.size() == 4,
          "retain GNU result attributes with nothrow, pure, and compatible plain prototypes");
    if (parsed && parsed->functions.size() == 4) {
      const auto& resized = parsed->functions[0];
      const auto& ranked = parsed->functions[1];
      const auto& plain = parsed->functions[2];
      const auto& plain_rank = parsed->functions[3];
      const auto resized_attrs = in.seqs.elements(resized.declaration.attributes);
      const auto ranked_attrs = in.seqs.elements(ranked.declaration.attributes);
      check(resized.declaration.type == plain.declaration.type && resized.declaration.entity == plain.declaration.entity &&
            resized.declaration.linkage == plain.declaration.linkage && plain.gnu_warn_unused_result_tokens.empty() &&
            ranked.declaration.type == plain_rank.declaration.type && ranked.declaration.entity == plain_rank.declaration.entity &&
            ranked.declaration.linkage == plain_rank.declaration.linkage && plain_rank.gnu_warn_unused_result_tokens.empty() &&
            resized_attrs.size() == 2 && ranked_attrs.size() == 2 &&
            in.seqs.size(plain.declaration.attributes) == 0 && in.seqs.size(plain_rank.declaration.attributes) == 0,
            "keep the attribute on the written declaration and preserve the common function type and binding");
      if (resized_attrs.size() == 2 && ranked_attrs.size() == 2 &&
          resized.gnu_warn_unused_result_tokens.size() == 1 && ranked.gnu_warn_unused_result_tokens.size() == 1) {
        const auto verify = [&](ast::NodeId node, ast::u32 token, std::string_view spelling, ast::u32 width,
                                std::size_t spelling_offset, std::size_t site_offset) {
          const auto attribute = in.ast.get<ast::Attribute>(node);
          check(in.names.spelling(attribute.scope) == "gnu" && in.names.spelling(attribute.name) == spelling &&
                in.ast.children(attribute.args).empty() && in.ast.width(node) == width &&
                input.region.spelling(input.region.tokens[token]) == spelling &&
                input.region.locs[token].offset == spelling_offset && input.region.site(token).offset == site_offset,
                "preserve the written GNU name, argument extent, and macro or direct source");
        };
        verify(resized_attrs[1], resized.gnu_warn_unused_result_tokens.front(), "__warn_unused_result__", 3,
               pointers.find("__warn_unused_result__"), pointers.rfind("REPORT_RESULT"));
        verify(ranked_attrs[0], ranked.gnu_warn_unused_result_tokens.front(), "warn_unused_result", 1,
               pointers.find("warn_unused_result,"), pointers.find("warn_unused_result,"));
        check(in.names.spelling(in.ast.get<ast::Attribute>(resized_attrs[0]).name) == "__nothrow__" &&
              in.names.spelling(in.ast.get<ast::Attribute>(ranked_attrs[1]).name) == "__pure__",
              "retain both adjacent GNU attributes");
      } else {
        check(false, "retain each written GNU result attribute's source token");
      }
    }

    const auto scalar = pp::preprocess(session, scalars, file);
    const auto scalar_result = analyze(scalar.region);
    check(scalar.diags.empty() && scalar_result && scalar_result->functions.size() == 4,
          "admit both bare and empty GNU spellings on scalar prototypes");
    if (scalar_result && scalar_result->functions.size() == 4) {
      for (std::size_t index = 0; index < scalar_result->functions.size(); ++index) {
        const auto& declaration = scalar_result->functions[index].declaration;
        const auto attributes = in.seqs.elements(declaration.attributes);
        check(attributes.size() == 1 && in.ast.width(attributes.front()) == (index % 2 ? 3 : 1),
              "address the original spelling and argument extent on each scalar declaration");
      }
    }
    const auto use = pp::preprocess(session, consumed, file);
    const auto use_result = analyze(use.region);
    check(use.diags.empty() && use_result && use_result->functions.size() == 4 &&
          use_result->functions.back().definition,
          "an ordinary direct call consumes a compatible prototype's non-void result");

    constexpr std::string_view mixed =
        "extern int (measure)(int *base) __attribute__((nonnull(1), __const__, warn_unused_result())), "
        "other(int *base); extern int measure(int *);";
    const auto list = pp::preprocess(session, mixed, file);
    const auto sibling = analyze(list.region);
    check(list.diags.empty() && sibling && sibling->functions.size() == 3 &&
          sibling->functions[0].gnu_nonnull_tokens.size() == 1 && sibling->functions[0].gnu_const_tokens.size() == 1 &&
          sibling->functions[0].gnu_warn_unused_result_tokens.size() == 1 &&
          in.seqs.size(sibling->functions[0].declaration.attributes) == 3 &&
          in.seqs.size(sibling->functions[1].declaration.attributes) == 0 &&
          sibling->functions[0].group.identity == sibling->functions[2].group.identity &&
          sibling->functions[2].gnu_warn_unused_result_tokens.empty(),
          "a result annotation on a grouped prototype remains local to that declarator");

    const auto reject = [&](std::string_view source, c23::TranslationUnitProblem reason, std::string_view token) {
      const auto bad = pp::preprocess(session, source, file);
      const auto rejection = analyze(bad.region);
      const auto* problem = rejection ? nullptr : std::get_if<c23::TranslationUnitProblem>(&rejection.error().failure);
      check(bad.diags.empty() && problem && *problem == reason && rejection.error().at.item == item &&
            bad.region.site(rejection.error().at.offset).offset == source.find(token) && !rejection.error().previous,
            "reject the bounded GNU prototype form at its actual token");
    };
    reject(integer_argument, gnu_warn_unused_result_arguments, "42");
    reject(string_argument, gnu_warn_unused_result_arguments, "\"read the returned ticket\"");
    reject(void_result, unsupported_gnu_warn_unused_result_void_return, "warn_unused_result");
    reject("typedef void Empty; Empty reset(int) __attribute__((__warn_unused_result__));",
           unsupported_gnu_warn_unused_result_void_return, "__warn_unused_result__");
    reject("void *resize(void *, int) __attribute__((warn_unused_result, __alloc_size__(2)));",
           unsupported_gnu_function_attribute, "__alloc_size__");
    reject(prefix_definition, unsupported_declaration_specifier, "__attribute__");
    reject(late_declaration, unsupported_gnu_function_attribute_position, "__attribute__");
    reject("int set_value(int n) __attribute__((warn_unused_result)) { return n; }",
           unsupported_gnu_function_attribute_position, "__attribute__");
  }
}

// #3781. GNU prototype suffixes only. Standard noreturn (N3096 §6.7.12.6)
// and attributed pointer compatibility (#3780) have separate rules.
void gnu_noreturn_prototypes() {
  using enum c23::TranslationUnitProblem;
  constexpr auto path = "/c23-unit/gnu-noreturn.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view source =
      "#define TERMINATES __attribute__((__noreturn__()))\n"
      "extern void die(const char *, unsigned int) __attribute__((__nothrow__)) TERMINATES;\n"
      "extern void die(const char *, unsigned int);\n"
      "extern int stop(int) __attribute__((noreturn));\n"
      "extern int stop(int);\n"
      "int forward(int code) { return stop(code); }\n";
  const auto& target = ast::x86_64_linux;
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    ast::Interners in;
    HeaderHost host;
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &target;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, ast::seed(path), item, region, &arena);
    };
    const auto input = pp::preprocess(session, source, path);
    const auto parsed = analyze(input.region);
    check(input.diags.empty() && parsed && parsed->functions.size() == 5,
          "read both trailing GNU noreturn spellings and a later ordinary direct call");
    if (parsed && parsed->functions.size() == 5) {
      const auto verify = [&](std::size_t index, std::string_view spelling, std::size_t attributes_count,
                              ast::u32 width, std::size_t written_at, std::size_t expanded_at) {
        const auto& written = parsed->functions[index];
        const auto& plain = parsed->functions[index + 1];
        const auto& declaration = written.declaration;
        const auto attributes = in.seqs.elements(declaration.attributes);
        check(declaration.entity == plain.declaration.entity && declaration.type == plain.declaration.type &&
              declaration.flags == plain.declaration.flags && declaration.linkage == plain.declaration.linkage &&
              in.seqs.size(plain.declaration.attributes) == 0 && plain.gnu_noreturn_tokens.empty(),
              "plain redeclarations retain C type, flags, linkage and identity");
        check(attributes.size() == attributes_count && written.gnu_noreturn_tokens.size() == 1,
              "retain each written GNU attribute once");
        if (attributes.size() != attributes_count || written.gnu_noreturn_tokens.size() != 1) return;
        const auto token = written.gnu_noreturn_tokens.front();
        const auto attribute = in.ast.get<ast::Attribute>(attributes.back());
        check(in.names.spelling(attribute.name) == spelling && in.names.spelling(attribute.scope) == "gnu" &&
              in.ast.children(attribute.args).empty() && in.ast.width(attributes.back()) == width &&
              input.region.locs[token].offset == written_at && input.region.site(token).offset == expanded_at,
              "retain spelling, full token span, and source anchor");
        if (attributes_count == 2)
          check(in.names.spelling(in.ast.get<ast::Attribute>(attributes.front()).name) == "__nothrow__" &&
                written.group.first_gnu_nothrow && written.group.first_gnu_nothrow == plain.group.first_gnu_nothrow,
                "preserve the earlier nothrow occurrence through the plain declaration");
      };
      verify(0, "__noreturn__", 2, 3, source.find("__noreturn__"), source.rfind("TERMINATES"));
      const auto bare = source.rfind("noreturn");
      verify(2, "noreturn", 1, 1, bare, bare);
      check(parsed->functions.back().definition.has_value(), "retain the ordinary direct call body");
    }
    constexpr std::string_view repeated =
        "int halt(int) __attribute__((noreturn(), nothrow, __noreturn__)), resume(int);";
    const auto list = pp::preprocess(session, repeated, path);
    const auto result = analyze(list.region);
    check(list.diags.empty() && result && result->functions.size() == 2, repeated);
    if (result && result->functions.size() == 2) {
      const auto& first = result->functions.front();
      const auto& sibling = result->functions.back();
      const auto attrs = in.seqs.elements(first.declaration.attributes);
      check(first.gnu_noreturn_tokens.size() == 2 && first.gnu_nothrow_tokens.size() == 1 &&
            sibling.gnu_noreturn_tokens.empty() && sibling.gnu_nothrow_tokens.empty() &&
            in.seqs.size(sibling.declaration.attributes) == 0 && attrs.size() == 3 &&
            in.names.spelling(in.ast.get<ast::Attribute>(attrs[0]).name) == "noreturn" &&
            in.names.spelling(in.ast.get<ast::Attribute>(attrs[1]).name) == "nothrow" &&
            in.names.spelling(in.ast.get<ast::Attribute>(attrs[2]).name) == "__noreturn__" &&
            list.region.site(first.gnu_noreturn_tokens[0]).offset == repeated.find("noreturn") &&
            list.region.site(first.gnu_noreturn_tokens[1]).offset == repeated.find("__noreturn__"),
            "keep each written suffix in order on its own declarator");
    }
    const auto reject = [&](std::string_view text, c23::TranslationUnitProblem reason, std::string_view anchor) {
      const auto input = pp::preprocess(session, text, path);
      const auto rejected = analyze(input.region);
      const auto* problem = rejected ? nullptr : std::get_if<c23::TranslationUnitProblem>(&rejected.error().failure);
      check(input.diags.empty() && problem && *problem == reason && rejected.error().at.item == item &&
            input.region.site(rejected.error().at.offset).offset == text.find(anchor), text);
    };
    constexpr std::string_view object = "int status __attribute__((noreturn));";
    const auto misplaced = pp::preprocess(session, object, path);
    const auto object_result = analyze(misplaced.region);
    check(misplaced.diags.empty() && !object_result && object_result.error().at.item == item &&
          misplaced.region.site(object_result.error().at.offset).offset == object.find("__attribute__"),
          "the GNU prototype suffix remains unavailable on an object declarator");
    constexpr std::string_view conflict =
        "int stop(int) __attribute__((noreturn)); int stop(unsigned int);";
    const auto changed = pp::preprocess(session, conflict, path);
    const auto incompatible = analyze(changed.region);
    const auto* error = incompatible ? nullptr : std::get_if<c23::FunctionDeclarationError>(&incompatible.error().failure);
    check(changed.diags.empty() && error && error->problem == c23::FunctionDeclarationProblem::incompatible_type &&
          changed.region.site(incompatible.error().at.offset).offset == conflict.rfind("stop") &&
          incompatible.error().previous &&
          changed.region.site(incompatible.error().previous->offset).offset == conflict.find("stop"),
          "a changed parameter type diagnoses the later name and cites the annotated prototype");
    reject("__attribute__((noreturn)) void f(void);", unsupported_declaration_specifier, "__attribute__");
    reject("int f(void) { return 1; } int f(void) __attribute__((noreturn));",
           unsupported_gnu_function_attribute_position, "__attribute__");
    reject("int f(void) __attribute__((__noreturn__(2)));", gnu_noreturn_arguments, "2");
    reject("int f(void) __attribute__((noreturn(1)));", gnu_noreturn_arguments, "1");
    reject("int f(void) __attribute__((noreturn());", invalid_gnu_function_attribute, ";");
    reject("int f(void) __attribute__((noreturn)) __attribute__((__cold__));",
           unsupported_gnu_function_attribute, "__cold__");
    reject("int f(void) __attribute__((noreturn)) { return 1; }",
           unsupported_gnu_function_attribute_position, "__attribute__");
  }
}

// #3818. N3096 §§6.2.7, 6.7.6.3 and 6.7.8. Adapt cdcb695cc to
// the current record definitions and supported GNU attribute set.
void file_scope_record_value_prototypes(const ast::Target& target) {
  constexpr auto file = "/c23-unit/record-result.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view source =
      "struct Ledger; typedef struct Ledger Initial;\n"
      "#define RESULT_ALIAS Initial\n"
      "extern RESULT_ALIAS describe(int key) __attribute__((__const__, __nothrow__, __warn_unused_result__));\n"
      "struct Ledger { int code; long count; };\n"
      "typedef Initial Completed; extern Completed describe(int key);\n";
  constexpr std::array qualified{
      "typedef struct { int code; } Entry; const Entry sample(void); Entry sample(void);",
      "typedef struct { int code; } Entry; typedef const Entry Frozen; Frozen sample(void); Entry sample(void);"};
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    HeaderHost host;
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &target;
    pp::Session session(host, config);
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, ast::seed(file), item, region, &arena);
    };
    const auto input = pp::preprocess(session, source, file);
    const auto parsed = analyze(input.region);
    check(input.diags.empty() && parsed && parsed->functions.size() == 2 && parsed->objects.empty(),
          "accept a direct record result before completion and its compatible redeclaration");
    if (parsed && parsed->functions.size() == 2) {
      const auto& first = parsed->functions.front();
      const auto& second = parsed->functions.back();
      const auto fn = in.types.get<ast::TFunction>(in.canonical(first.declaration.type));
      const auto complete = std::ranges::find_if(parsed->records, [](const auto& record) { return !record.members.empty(); });
      check(first.declaration.entity == second.declaration.entity && first.declaration.type == second.declaration.type &&
            fn.linkage == ast::LangLinkage::c && in.types.is<ast::TClass>(fn.ret) && complete != parsed->records.end() &&
            fn.ret == complete->type &&
            in.types.is<ast::STypedef>(first.written_return_type) && in.types.is<ast::STypedef>(second.written_return_type) &&
            first.written_return_type != second.written_return_type && !first.definition && !second.definition &&
            first.gnu_const_tokens.size() == 1 && second.gnu_const_tokens.empty() &&
            first.gnu_nothrow_tokens.size() == 1 && second.gnu_nothrow_tokens.empty() &&
            first.gnu_warn_unused_result_tokens.size() == 1 && second.gnu_warn_unused_result_tokens.empty() &&
            input.region.site(first.gnu_warn_unused_result_tokens.front()).offset == source.find("__warn_unused_result__"),
            "share one nominal C signature while retaining the aliases and three written GNU attributes");
      check(first.return_record_typedef && second.return_record_typedef &&
            input.region.site(first.return_record_typedef->use_token).offset == source.rfind("RESULT_ALIAS") &&
            input.region.locs[first.return_record_typedef->use_token].offset == source.find("Initial", source.find("#define")) &&
            input.region.site(first.return_record_typedef->declaration_token).offset == source.find("Initial") &&
            input.region.site(second.return_record_typedef->use_token).offset == source.rfind("Completed") &&
            input.region.site(second.return_record_typedef->declaration_token).offset == source.find("Completed"),
            "retain macro spelling and invocation and the declaration site of each result alias");
    }

    constexpr std::string_view value =
        "typedef struct { int quot; int rem; } Pair; extern Pair make(int, int); Pair (make)(int, int);";
    const auto direct = pp::preprocess(session, value, file);
    const auto grouped = analyze(direct.region);
    check(direct.diags.empty() && grouped && grouped->functions.size() == 2 &&
          grouped->functions.front().group.identity == grouped->functions.back().group.identity &&
          grouped->functions.back().return_record_typedef &&
          direct.region.site(grouped->functions.back().return_record_typedef->use_token).offset == value.rfind("Pair"),
          "a tagless record typedef is valid on both ordinary and grouped direct declarations");

    for (const std::string_view text : qualified) {
      const auto spelling = pp::preprocess(session, text, file);
      const auto result = analyze(spelling.region);
      if (mode == ast::Compatibility::clang) {
        const auto* problem = result ? nullptr : std::get_if<c23::FunctionDeclarationError>(&result.error().failure);
        check(problem && problem->problem == c23::FunctionDeclarationProblem::incompatible_type &&
              spelling.region.site(result.error().at.offset).offset == text.rfind("sample") &&
              result.error().previous && spelling.region.site(result.error().previous->offset).offset == text.find("sample"),
              "Clang's prototype mode keeps written and typedef-hidden qualifiers and reports both sites");
      } else {
        check(result && result->functions.size() == 2 &&
              result->functions.front().declaration.type == result->functions.back().declaration.type,
              "spec and GCC prototype modes ignore top-level result qualifiers");
      }
    }
  }
}

// #3662, N3096 §§6.2.1/7, 6.2.3, 6.7.6.1, 6.7.6.3/14 and 6.7.8/3.
// Adapt 36a0696cc to the C23 token session and current file-scope API.
void alias_pointer_results(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/c23-unit/record-typedef-return.c";
  constexpr std::string_view text =
      "typedef struct Harbor HarborAlias;\n"
      "#define RETURN_ALIAS HarborAlias\n"
      "const RETURN_ALIAS *find_harbor(void) __attribute__((__nothrow__));\n"
      "struct Harbor { int depth; };\n"
      "const struct Harbor *find_harbor(void);\n"
      "typedef const struct Harbor *ReadPointer;\n"
      "ReadPointer find_harbor(void);\n"
      "typedef struct Harbor HarborAlias;\n"
      "HarborAlias const *find_harbor(void);\n"
      "typedef struct Port { int depth; } Port;\n"
      "extern volatile Port *find_port(void);\n";
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pp::Session session(host, config);
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto input = pp::preprocess(session, text, file);
  const auto unit = c23::analyze_translation_unit(in, target, mode, ast::seed(file), ast::ItemId{1}, input.region, &arena);
  if (!input.diags.empty() || !unit || unit->functions.size() != 5 || !unit->objects.empty() || unit->records.empty()) {
    check(false, "reconcile named typedef results across completion and raw-tag and pointer-alias declarations");
    return;
  }
  const auto& functions = unit->functions;
  const auto& first = functions.front();
  const auto& raw = functions[1];
  const auto& pointer_alias = functions[2];
  const auto& repeat = functions[3];
  const auto& other = functions[4];
  const auto result = [&](const auto& fn) {
    return in.types.get<ast::TFunction>(in.canonical(fn.declaration.type)).ret;
  };
  const auto nominal = unit->records.front().type;
  const auto expected = ast::pointer_to(in, in.qualified(nominal, ast::Cv::const_));
  check(std::ranges::all_of(functions | std::views::take(4), [&](const auto& fn) {
          return fn.declaration.type == first.declaration.type && fn.declaration.entity == first.declaration.entity &&
                 fn.group.identity == first.group.identity && !fn.definition;
        }) && result(first) == expected && first.gnu_nothrow_tokens.size() == 1,
        "all four declarations name the same C function with a pointer to the const completed tag");
  const auto& region = input.region;
  if (!first.return_record_typedef || !repeat.return_record_typedef || !other.return_record_typedef ||
      !in.types.is<ast::TPointer>(first.written_return_type)) {
    check(false, "each record synonym retains its own written occurrence");
    return;
  }
  const auto use = *first.return_record_typedef;
  const auto written = in.types.get<ast::TPointer>(first.written_return_type).pointee;
  check(in.types.is<ast::STypedef>(written) && in.canonical(first.written_return_type) == expected &&
        !first.return_struct_tag && raw.return_struct_tag && !raw.return_record_typedef &&
        !pointer_alias.return_record_typedef && in.types.is<ast::STypedef>(pointer_alias.written_return_type) &&
        region.site(use.declaration_token).offset == text.find("HarborAlias") &&
        region.site(use.use_token).offset == text.find("RETURN_ALIAS *") && region.locs[use.use_token].expansion != 0 &&
        repeat.return_record_typedef->declaration_token == use.declaration_token &&
        region.site(repeat.return_record_typedef->use_token).offset == text.find("HarborAlias const"),
        "macro and plain result sites reach the first ordinary declaration independently of tag references");
  check(region.site(other.return_record_typedef->declaration_token).offset == text.find("Port;") &&
        region.site(other.return_record_typedef->use_token).offset == text.find("Port *") &&
        ast::is_pointer(in, result(other)) && ast::cv_of(ast::pointee_of(in, result(other))) == ast::Cv::volatile_ &&
        ast::without_cv(ast::pointee_of(in, result(other))) != nominal,
        "the same-spelled alias names its own complete tag and retains volatile on the pointee");
}

// #3561. N3096 §§6.2.3, 6.7.2.3, 6.7.6.1 and 6.7.6.3.
// Adapt 89a871dfd to repeat the same source path after layout edits.
void tagged_pointer_results(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/c23-unit/tagged-pointer-return.c";
  constexpr ast::ItemId item{1};
  const auto owner = ast::seed(file);
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pp::Session session(host, config);
  ast::Interners in;
  sema::Types types(in, target);
  const auto inspect = [&](pp::Session& pp_session, ast::Fp128 tu, bool wide) -> std::optional<ast::QualType> {
    const auto text = std::format(
        "typedef int Harbor; struct Harbor;\n"
        "extern const struct Harbor *read_port(Harbor) __attribute__((__nothrow__));\n"
        "struct Harbor {{ {} level; }};\n"
        "#define PORT struct Harbor\n"
        "extern PORT const *read_port(int level);\n"
        "typedef const struct Harbor *Result;\n"
        "Result read_port(int);\n"
        "struct Wharf {{ int level; }};\n"
        "struct Wharf const *read_other(void);\n"
        "volatile struct Harbor *first(void), *second(void);\n",
        wide ? "long long" : "int");
    const auto input = pp::preprocess(pp_session, text, file);
    std::pmr::monotonic_buffer_resource arena;
    const auto unit = c23::analyze_translation_unit(in, target, mode, tu, item, input.region, &arena);
    if (!input.diags.empty() || !unit || unit->functions.size() != 6 || !unit->objects.empty() ||
        unit->records.empty()) return std::nullopt;
    const auto nominal = unit->records.front().type;
    const auto body = std::ranges::find_if(unit->records, [&](const auto& record) {
      return record.type == nominal && !record.members.empty();
    });
    if (body == unit->records.end() || body->members.size() != 1) return std::nullopt;
    const auto placement = types.fixed_scalar_placement(body->members.front().type);
    if (!placement || placement->size != (wide ? 8u : 4u)) return std::nullopt;
    const auto& functions = unit->functions;
    const auto& first = functions[0];
    const auto& expanded = functions[1];
    const auto& alias = functions[2];
    const auto result = [&](const auto& fn) {
      return in.types.get<ast::TFunction>(in.canonical(fn.declaration.type)).ret;
    };
    const auto pointer = ast::pointer_to(in, in.qualified(nominal, ast::Cv::const_));
    const auto signature = ast::function_type(in, pointer, std::array{ast::builtin(in, ast::Builtin::int_)},
                                               {.linkage = ast::LangLinkage::c});
    check(first.declaration.type == signature && expanded.declaration.type == signature &&
          alias.declaration.type == signature && first.group.identity == expanded.group.identity &&
          first.group.identity == alias.group.identity && first.gnu_nothrow_tokens.size() == 1 &&
          first.written_return_type == pointer && in.types.is<ast::STypedef>(alias.written_return_type) &&
          in.canonical(alias.written_return_type) == pointer && !alias.return_struct_tag &&
          result(functions[3]) != pointer,
          "the ordinary int alias does not hide the tag, and the pointer alias preserves its qualified target");
    if (!first.return_struct_tag || !expanded.return_struct_tag) return std::nullopt;
    const auto tag = *first.return_struct_tag;
    const auto macro = *expanded.return_struct_tag;
    const auto& region = input.region;
    check(tag.declaration_token == macro.declaration_token &&
          region.site(tag.declaration_token).offset == text.find("Harbor;\n") &&
          region.site(tag.use_token).offset == text.find("Harbor *read_port") &&
          region.spelling(region.tokens[macro.use_token]) == "Harbor" &&
          region.site(macro.use_token).offset == text.find("PORT const") && region.locs[macro.use_token].expansion != 0,
          "both result uses name the first tag declaration, retaining physical and expanded source sites");
    const auto observed = ast::pointer_to(in, in.qualified(nominal, ast::Cv::volatile_));
    check(result(functions[4]) == observed && result(functions[5]) == observed &&
          functions[4].return_struct_tag && functions[5].return_struct_tag &&
          functions[4].return_struct_tag->use_token == functions[5].return_struct_tag->use_token &&
          functions[5].return_struct_tag->declaration_token == tag.declaration_token,
          "both pointer declarators share the written volatile tag and its original declaration");
    return result(first);
  };
  const auto initial = inspect(session, owner, false);
  pp::Session fresh(host, config);
  const auto changed = inspect(session, owner, true);
  check(initial && initial == changed && changed == inspect(fresh, owner, true) &&
        initial == inspect(session, owner, false), "4 to 8 to 4 byte completion edits preserve the result type");
  const auto other = inspect(session, ast::seed("/c23-unit/other-tag.c"), false);
  check(initial && other && *other != *initial, "another translation unit receives its own nominal pointee");
}

// #3755 and #3769. N3096 §§6.3.2.1, 6.3.2.3, 6.5.2.2, 6.5.16.1, 6.7.6.3 and 6.8.6.4.
void wide_forwarding() {
  constexpr auto path = "/c23-unit/count.c";
  constexpr std::string_view text =
      "typedef unsigned long Count; typedef struct Stream *Handle;\n"
      "extern Count limit(Handle, Count);\n"
      "static inline Count relay(Handle p, Count n) { return limit(p, n); }\n"
      "unsigned long bound(struct Stream *p, unsigned long n) { return relay(p, n); }\n"
      "int encode(unsigned char *, unsigned long *, const unsigned char *, unsigned long, int);\n"
      "int pack(unsigned char *d, Count *len, const unsigned char *s, Count n, int level) {\n"
      "  return encode(d, len, s, n, level);\n}\n"
      "int plain(int); int old(int n) { return plain(n); }\n"
      "unsigned long wide(unsigned long); Count scalar(Count n) { return wide(n); }\n";
  HeaderHost host;
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pp::Session session(host, config);
      ast::Interners in;
      std::pmr::monotonic_buffer_resource arena;
      constexpr ast::ItemId item{1};
      const auto analyze = [&](const pp::Region& region) {
        return c23::analyze_translation_unit(in, *target, mode, ast::seed(path), item, region, &arena);
      };
      const auto input = pp::preprocess(session, text, path);
      const auto parsed = analyze(input.region);
      check(input.diags.empty() && parsed && parsed->functions.size() == 9, text);
      if (!parsed || parsed->functions.size() != 9) continue;
      const auto& functions = parsed->functions;
      const auto count = ast::builtin(in, ast::Builtin::unsigned_long);
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      const auto byte = ast::builtin(in, ast::Builtin::unsigned_char);
      const auto parameters = in.seqs.elements(in.types.get<ast::TFunction>(functions[0].declaration.type).params);
      check(parameters.size() == 2, "the external limit declaration takes the stream and its count");
      if (parameters.size() != 2) continue;
      const auto handle = parameters.front();
      check(ast::is_pointer(in, handle) && in.types.is<ast::TClass>(ast::pointee_of(in, handle)) &&
            in.types.is<ast::STypedef>(functions[1].written_return_type) &&
            functions[1].declaration.linkage == ast::Linkage::internal &&
            functions[2].written_return_type == count, "preserve the written alias on the internal wide relay");
      const auto forwards = [&](unsigned index, ast::QualType result, const auto& types) {
        const auto& wrapper = functions[index];
        const auto& callee = functions[index - 1].declaration;
        if (!wrapper.definition || wrapper.declaration.type != callee.type ||
            callee.type != ast::function_type(in, result, types, {.linkage = ast::LangLinkage::c})) return false;
        const auto expression = returned_expression(in, *wrapper.definition);
        if (!in.ast.is<ast::Call>(expression)) return false;
        const auto call = in.ast.get<ast::Call>(expression);
        const auto args = in.ast.children(call.args);
        if (call.function != callee.entity || call.info.type != result || args.size() != types.size()) return false;
        for (unsigned i = 0; i < args.size(); ++i) {
          if (args[i].at != 2 + 2 * i || !in.ast.is<ast::ImplicitConversion>(args[i].id)) return false;
          const auto read = in.ast.get<ast::ImplicitConversion>(args[i].id);
          if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read.info.type) != types[i] ||
              !in.ast.is<ast::LocalRef>(read.operand.id)) return false;
          const auto slot = in.ast.get<ast::LocalRef>(read.operand.id);
          if (slot.local != i || in.canonical(slot.info.type) != types[i]) return false;
        }
        return true;
      };
      check(forwards(1, count, std::array{handle, count}) && forwards(2, count, std::array{handle, count}),
            "the bound and inline relay return the original wide call without a narrowing conversion");
      check(forwards(4, integer, std::array{ast::pointer_to(in, byte), ast::pointer_to(in, count),
                                           ast::pointer_to(in, ast::with_cv(byte, ast::Cv::const_)), count, integer}),
            "typed compression arguments preserve writable length, immutable bytes, wide count and level");
      check(forwards(6, integer, std::array{integer}) && forwards(8, count, std::array{count}),
            "ordinary int and unsigned long wrappers share the same slot conversions");

      using enum c23::DirectIntCallProblem;
      const auto reject = [&](std::string_view bad, c23::DirectIntCallProblem problem) {
        const auto tokens = pp::preprocess(session, bad, path);
        const auto unit = analyze(tokens.region);
        const auto* error = unit ? nullptr : std::get_if<c23::IntReturnBodyError>(&unit.error().failure);
        check(tokens.diags.empty() && error && has_return_problem(*error, problem) &&
              unit.error().at.item == item && tokens.region.site(unit.error().at.offset).offset == bad.rfind("arg"), bad);
      };
      reject("struct A; struct B; unsigned long take(struct A *); "
             "unsigned long f(struct B *arg) { return take(arg); }", incompatible_address_argument);
      reject("struct A; unsigned long take(struct A *); "
             "unsigned long f(const struct A *arg) { return take(arg); }", discarded_pointer_qualifiers);
      reject("int take(unsigned char *); int f(const unsigned char *arg) { return take(arg); }",
             discarded_pointer_qualifiers);
      reject("int take(unsigned long *); int f(unsigned char *arg) { return take(arg); }",
             incompatible_address_argument);
    }
  }
}

// N3096 §§6.7.6.1, 6.7.6.3, 6.5.2.2 and 6.8.6.4. Written
// aliases survive declaration processing. The call uses the canonical result.
void pointer_results() {
  constexpr std::string_view file = "/c23-unit/labels.c";
  constexpr std::string_view text =
      "typedef const char Unit; typedef Unit *Label;\n"
      "Unit *lookup(int); const char *lookup(int); Label lookup(int);\n"
      "static Label relay(int code) { return lookup(code); }\n"
      "const char *label(int code) { return relay(code); }\n";
  const auto input = pp::preprocess(text, file);
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto tu = c23::analyze_translation_unit(in, ast::x86_64_linux, mode, ast::seed(file), ast::ItemId{1},
                                                  input.region, &arena);
    check(input.diags.empty() && tu && tu->functions.size() == 5, text);
    if (!tu || tu->functions.size() != 5) continue;
    const auto& functions = tu->functions;
    const auto character = ast::builtin(in, ast::Builtin::char_, ast::Cv::const_);
    const auto pointer = ast::pointer_to(in, character);
    const auto written = functions[0].written_return_type;
    check(in.types.is<ast::TPointer>(written) &&
          in.types.is<ast::STypedef>(in.types.get<ast::TPointer>(written).pointee) &&
          in.canonical(written) == pointer && functions[1].written_return_type == pointer &&
          in.types.is<ast::STypedef>(functions[2].written_return_type) &&
          functions[2].written_return_type == functions[3].written_return_type,
          "retain aliases of the pointee and of the complete pointer separately");
    check(functions[0].declaration.entity == functions[1].declaration.entity &&
          functions[0].declaration.entity == functions[2].declaration.entity &&
          functions[3].declaration.linkage == ast::Linkage::internal,
          "compatible declarations bind one lookup and the wrapper has internal linkage");
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto signature = ast::function_type(in, pointer, std::array{integer}, {.linkage = ast::LangLinkage::c});
    for (const auto& fn : functions) check(fn.declaration.type == signature, text);
    for (const auto i : {3, 4}) {
      check(functions[i].definition.has_value(), text);
      if (!functions[i].definition) continue;
      const auto& body = *functions[i].definition;
      const auto stmt = in.ast.children(in.ast.get<ast::Compound>(body.body.tree).stmts).back();
      const auto value = in.ast.get<ast::Return>(stmt.id).value;
      check(in.ast.is<ast::Call>(value.id), "return a matching call without an intervening conversion");
      if (!in.ast.is<ast::Call>(value.id)) continue;
      const auto call = in.ast.get<ast::Call>(value.id);
      const auto args = in.ast.children(call.args);
      const auto at = body.begin + stmt.at + value.at;
      const auto offset = text.find(i == 3 ? "lookup(code)" : "relay(code)");
      check(call.info.type == pointer && call.info.category == ast::ValueCategory::prvalue &&
            call.function == functions[i - 1].declaration.entity && in.ast.width(value.id) == 4 &&
            input.region.site(at).offset == offset && args.size() == 1 && args[0].at == 2 &&
            input.region.site(at + args[0].at).offset == text.find("code", offset), text);
      if (args.size() != 1) continue;
      const auto read = in.ast.get<ast::ImplicitConversion>(args.front().id);
      check(read.info.type == integer && read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
            in.ast.get<ast::LocalRef>(read.operand.id).local == 0, "forward the named int parameter");
    }
  }
}

// N3096 §§6.3.1, 6.6, 6.7.10 and 6.9.2. The initializer is
// evaluated in its own types before conversion to the declared object.
void file_scope_initializers() {
  using B = ast::Builtin;
  struct Case {
    std::string_view type;
    B kind;
    std::string_view expression;
    std::int64_t expected;
  };
  constexpr std::array cases{
      Case{"bool", B::bool_, "1ULL << 40", 1},
      Case{"_Bool", B::bool_, "0 && (1 / 0)", 0},
      Case{"char", B::char_, "'A' + 1", 66},
      Case{"unsigned char", B::unsigned_char, "0x102U", 2},
      Case{"signed char", B::signed_char, "255U", -1},
      Case{"short", B::short_, "{}", 0},
      Case{"int", B::int_, "{3}", 3},
      Case{"unsigned char", B::unsigned_char, "{0 ? 3, 4 : 258,}", 2},
      Case{"unsigned short", B::unsigned_short, "-2", 65534},
      Case{"int", B::int_, "0 ? 2147483647 + 1 : -17", -17},
      Case{"unsigned", B::unsigned_int, "0xffffffffU + 2U", 1},
      // The skipped comma's final unsigned operand still determines the
      // common type before conversion of the selected -1 to long.
      Case{"long", B::long_, "0 ? 1, 2U : -1", 4294967295LL},
      Case{"long", B::long_, "sizeof(7 / 0) + sizeof(long)", 12},
      Case{"unsigned long", B::unsigned_long, "(1UL << 40) + 5", 1099511627781LL},
      Case{"long long", B::long_long, "1 || (1LL << 64)", 1},
      Case{"unsigned long long", B::unsigned_long_long, "_Generic(1U, unsigned: 9, default: 9 / 0)", 9}};
  constexpr auto file = "/c23-unit/initializers.c";
  const auto& target = ast::x86_64_linux;
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  for (const auto& [type, kind, expression, expected] : cases) {
    const auto text = std::format("typedef const {} T; T public_value; extern T public_value = {}; "
                                  "T public_value; static {} private_value = {};", type, expression, type, expression);
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->objects.size() == 2, text);
    if (!unit || unit->objects.size() != 2) continue;
    const auto& visible = unit->objects.front();
    const auto& local = unit->objects.back();
    const auto value = ast::int_value(in, target, kind, expected);
    check(visible.linkage == ast::Linkage::external && in.types.is<ast::STypedef>(visible.type) &&
          in.canonical(visible.type) == ast::builtin(in, kind, ast::Cv::const_) &&
          visible.first_tentative == visible.first_token && visible.initializer &&
          input.region.site(visible.initializer->definition_token).offset == text.find("public_value =") &&
          visible.initializer->value == value, text);
    check(local.linkage == ast::Linkage::internal && local.type == ast::builtin(in, kind) &&
          !local.first_tentative && local.initializer && local.initializer->value == value, text);
  }
  // N3096 §6.7.10, N3220 §6.7.11. Braces delimit one assignment
  // expression. The converted expression still owns its original location.
  for (const auto& [type, expression] : std::array{
           std::pair{"unsigned char", "n + 2"}, std::pair{"int", "n = 4"},
           std::pair{"int", "n ? 1, 2 : 3"}, std::pair{"int *", "&n"}, std::pair{"int *", "0"}}) {
    const auto text = std::format(
        "int f(int n) {{ {0} a = {1}; {0} b = {{{1}}}; {0} c = {{{1},}}; return n; }}", type, expression);
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->functions.size() == 1 && unit->functions.front().definition, text);
    if (!unit || unit->functions.size() != 1 || !unit->functions.front().definition) continue;
    const auto& fn = *unit->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    check(slots.size() == 4 && stmts.size() == 4, text);
    if (slots.size() != 4 || stmts.size() != 4) continue;
    const auto plain = in.ast.get<ast::LocalVar>(slots[1].decl).init;
    for (unsigned i = 1; i <= 2; ++i) {
      const auto init = in.ast.get<ast::LocalVar>(slots[i + 1].decl).init;
      const auto decls = in.ast.children(in.ast.get<ast::DeclStmt>(stmts[i].id).decls);
      check(decls.size() == 1 && init.id == plain.id && slots[i + 1].type == slots[1].type &&
            input.region.site(fn.begin + stmts[i].at + decls.front().at + init.at).offset ==
                text.find(expression, text.find(i == 1 ? "b =" : "c =")), text);
    }
  }
  constexpr std::string_view braced =
      "int first = {1}, second = {sizeof first,}; "
      "int f(void) { static unsigned char x = {257,}, y = {2}; return x + y; }";
  const auto source = pp::preprocess(session, braced, file);
  const auto constants = analyze(source.region);
  check(source.diags.empty() && constants && constants->objects.size() == 2 &&
        constants->objects[0].initializer && constants->objects[1].initializer &&
        constants->objects[0].initializer->value == ast::int_value(in, target, B::int_, 1) &&
        constants->objects[1].initializer->value == ast::int_value(in, target, B::int_, 4) &&
        constants->functions.size() == 1 && constants->functions.front().definition, braced);
  if (constants && constants->functions.size() == 1 && constants->functions.front().definition) {
    const auto slots = in.seqs.elements(constants->functions.front().definition->body.locals);
    check(slots.size() == 2, braced);
    for (unsigned i = 0; i < slots.size(); ++i) {
      const auto decl = in.ast.get<ast::StaticVar>(slots[i].decl);
      check(decl.init.id == ast::NodeId::none && decl.value == ast::int_value(in, target, B::unsigned_char, i + 1),
            braced);
    }
  }
  // N3096 §§6.2.1, 6.5.3.4, 6.6 and 6.7.10. Each initializer
  // sees its own completed declarator and all preceding declarations.
  for (const auto& [text, expected] : std::array{
           std::pair{"int a[3]; int count = sizeof a / sizeof a[0];", 3},
           std::pair{"extern int a[5]; int a[], count = sizeof(a) / sizeof(int);", 5},
           std::pair{"int a[7], bytes = sizeof a, width = sizeof bytes + sizeof a;", 32},
           std::pair{"static int own = sizeof(own);", 4},
           std::pair{"extern int a[]; int width = sizeof a[0];", 4},
           std::pair{"typedef unsigned char Byte; int narrowed = (Byte)258;", 2},
           std::pair{"typedef short Row[3]; static int bytes = sizeof(Row);", 6},
           std::pair{"typedef unsigned short Word; Word first; int width = sizeof(Word) + sizeof first;", 4}}) {
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && !unit->objects.empty() && unit->objects.back().initializer &&
          unit->objects.back().initializer->value == ast::int_value(in, target, B::int_, expected), text);
  }
  // Later declarations cannot complete an earlier operand. Even a
  // visible object can supply only its type here, never a runtime read.
  for (const auto& [text, anchor] : std::array{
           std::pair{"extern int a[]; int n = sizeof a; int a[3];", "a;"},
           std::pair{"int a[]; int n = sizeof(a);", "(a)"},
           std::pair{"int n = sizeof later, later = 1;", "later"},
           std::pair{"int n = sizeof(Later); typedef int Later;", "Later"},
           std::pair{"int a[3]; int n = a[0];", "a[0]"},
           std::pair{"int x = 1, n = x;", "x;"},
           std::pair{"int n = n;", "n;"}}) {
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    const auto* problem = unit ? nullptr : std::get_if<c23::TranslationUnitProblem>(&unit.error().failure);
    check(input.diags.empty() && problem && *problem == c23::TranslationUnitProblem::invalid_object_initializer &&
          input.region.site(unit.error().at.offset).offset == std::string_view(text).find(anchor), text);
  }
  constexpr std::string_view list = "static int left = 0 ? 1, 2 : 13, right = 1 ? 17 : (1, 3);";
  const auto declarations = pp::preprocess(session, list, file);
  const auto values = analyze(declarations.region);
  check(declarations.diags.empty() && values && values->objects.size() == 2 &&
        values->objects[0].initializer && values->objects[1].initializer &&
        values->objects[0].initializer->value == ast::int_value(in, target, B::int_, 13) &&
        values->objects[1].initializer->value == ast::int_value(in, target, B::int_, 17),
        "only the outer comma separates the initialized file-scope objects");
  // Both arms can contain a comma. Locate the one actually evaluated.
  for (const std::string_view text : {"static int x = 1 ? 1, 2 : 13;", "static int x = 0 ? 1 : (2, 3);",
                                      "static int x = 1 ? 1, 2 : (3, 4);", "static int x = 0 ? 1, 2 : (3, 4);"}) {
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    const auto* problem = unit ? nullptr : std::get_if<c23::TranslationUnitProblem>(&unit.error().failure);
    const auto selected = text.contains("0 ?") ? text.rfind(',') : text.find(',');
    check(input.diags.empty() && problem && *problem == c23::TranslationUnitProblem::unsupported_object_initializer &&
          input.region.site(unit.error().at.offset).offset == selected, text);
  }
  // Keep depth logarithmic while checking hundreds of independent
  // predicates. Each leaf contributes its own value to the folded sum.
  constexpr int count = 512;
  const auto balanced = [](this auto&& self, int first, int n) -> std::string {
    if (n == 1) return std::format("({0} == 0 ? 7, 8 : {0})", first);
    return std::format("({} + {})", self(first, n / 2), self(first + n / 2, n / 2));
  };
  const auto wide = pp::preprocess(session, "static int sum = " + balanced(1, count) + ";", file);
  const auto folded = analyze(wide.region);
  check(wide.diags.empty() && folded && folded->objects.size() == 1 && folded->objects.front().initializer &&
        folded->objects.front().initializer->value == ast::int_value(in, target, B::int_, count * (count + 1) / 2),
        "each skipped comma leaves the next conditional independent in a balanced sum");
  for (const auto& [expression, anchor, message] : std::array{
           std::tuple{"1 && (7 / 0)", "7", "division by zero"},
           std::tuple{"0 ? 4 : 2147483647 + 1", "2147483647", "signed integer overflow"},
           std::tuple{"1U << 4294967296ULL", "1U", "shift count"},
           std::tuple{"_Generic(1, default: 3, int: 2 / 0)", "2", "division by zero"}}) {
    const auto text = std::format("static const unsigned char byte = {};", expression);
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    const auto* error = unit ? nullptr : std::get_if<c23::ObjectInitializerError>(&unit.error().failure);
    check(input.diags.empty() && error && error->detail.contains(message) &&
          input.region.site(unit.error().at.offset).offset == text.find(anchor), text);
  }
}

// N3096 §§6.2.1, 6.2.4 and 6.7.10. The local slot resolves
// each use, while its declaration owns one constant-initialized object.
void static_local_objects() {
  constexpr auto file = "/c23-unit/static-locals.c";
  constexpr std::string_view text =
      "typedef unsigned char Byte;\n"
      "int f(void) { static int n = 2 + 1, hits = {}; "
      "{ static int n; hits += ++n; } return n += hits; }\n"
      "int g(void) { static const Byte n = 0 ? 7 / 0 : 258; return n; }\n";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto input = pp::preprocess(text, file);
  const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                  ast::ItemId{1}, input.region, &arena);
  check(input.diags.empty() && unit && unit->objects.empty() && unit->functions.size() == 2, text);
  if (!unit || unit->functions.size() != 2) return;
  const auto& first = unit->functions.front().definition;
  const auto& second = unit->functions.back().definition;
  check(first && second, text);
  if (!first || !second) return;
  const auto slots = in.seqs.elements(first->body.locals);
  const auto other = in.seqs.elements(second->body.locals);
  check(slots.size() == 3 && other.size() == 1, text);
  if (slots.size() != 3 || other.size() != 1) return;
  std::set<ast::EntityId> entities;
  const auto verify = [&](const ast::LocalRec& slot, unsigned index, ast::QualType type, int value) {
    check(slot.type == type && slot.entity != ast::EntityId::none && entities.insert(slot.entity).second &&
          !(slot.flags & ast::local_flag::indeterminate) && in.ast.is<ast::StaticVar>(slot.decl), text);
    if (!in.ast.is<ast::StaticVar>(slot.decl)) return;
    const auto declaration = in.ast.get<ast::StaticVar>(slot.decl);
    check(declaration.local == index && declaration.value == ast::int_value(in, target, type, value) &&
          declaration.init.id == ast::NodeId::none && declaration.destructor == ast::EntityId::none,
          "each static has its converted value and no runtime initializer");
  };
  const auto integer = ast::builtin(in, ast::Builtin::int_);
  verify(slots[0], 0, integer, 3);
  verify(slots[1], 1, integer, 0);
  verify(slots[2], 2, integer, 0);
  verify(other[0], 0, ast::builtin(in, ast::Builtin::unsigned_char, ast::Cv::const_), 2);
  const auto stmts = in.ast.children(in.ast.get<ast::Compound>(first->body.tree).stmts);
  const auto decls = in.ast.children(in.ast.get<ast::DeclStmt>(stmts[0].id).decls);
  check(decls.size() == 2 && decls[0].id == slots[0].decl && decls[1].id == slots[1].decl &&
        input.region.site(first->begin + stmts[0].at + decls[1].at).offset == text.find("hits"),
        "the second declarator retains its own source position");
  const auto nested = in.ast.children(in.ast.get<ast::Compound>(stmts[1].id).stmts);
  const auto discard = in.ast.get<ast::ImplicitConversion>(in.ast.get<ast::ExprStmt>(nested.back().id).expr.id);
  const auto add = in.ast.get<ast::ScalarAssign>(discard.operand.id);
  const auto step = in.ast.get<ast::Unary>(add.rhs.id);
  const auto result = in.ast.get<ast::ScalarAssign>(returned_expression(in, *first));
  check(in.ast.get<ast::LocalRef>(add.lhs.id).local == 1 && in.ast.get<ast::LocalRef>(step.operand.id).local == 2 &&
        in.ast.get<ast::LocalRef>(result.lhs.id).local == 0, "leaving the nested block restores the outer static");
}

// N3096 §§6.2.1/7, 6.5.3.4, 6.6 and 6.7.10. The bound sees
// the outer array. Its initializer sees the completed inner declarator.
void block_static_sizeof() {
  constexpr auto file = "/c23-unit/block-static-sizeof.c";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  constexpr std::string_view text =
      "extern int file_data[5]; extern int incomplete[];\n"
      "void f(short n, int p[3]) {\n"
      "  short a[3]; typedef unsigned char Byte;\n"
      "  static int count = sizeof a / sizeof a[0], own = {sizeof own}, prior = sizeof count;\n"
      "  { static int a[sizeof a / sizeof a[0]] = {sizeof a, sizeof n, sizeof p}; }\n"
      "  static int restored = sizeof a, bytes = sizeof file_data, width = sizeof incomplete[0];\n"
      "  static int unevaluated = sizeof a[n++], alias = sizeof(Byte);\n"
      "}";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->functions.size() == 1 && unit->functions.front().definition, text);
  if (unit && unit->functions.size() == 1 && unit->functions.front().definition) {
    const auto& fn = *unit->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto row = ast::array_of(in, target, integer, ast::int_value(in, target, target.size_type, 3));
    constexpr std::array names{"count", "own", "prior", "a", "restored", "bytes", "width", "unevaluated", "alias"};
    constexpr std::array expected{3, 4, 4, 0, 6, 20, 4, 2, 1};
    check(slots.size() == 3 + names.size() && fn.static_locals.size() == names.size(), text);
    if (slots.size() == 3 + names.size() && fn.static_locals.size() == names.size()) {
      for (unsigned i = 0; i < names.size(); ++i) {
        const auto& slot = slots[i + 3];
        const auto [index, token] = fn.static_locals[i];
        check(index == i + 3 && in.names.spelling(slot.name) == names[i] &&
              input.region.spelling(input.region.tokens[token]) == names[i] && in.ast.is<ast::StaticVar>(slot.decl), text);
        if (!in.ast.is<ast::StaticVar>(slot.decl)) continue;
        const auto decl = in.ast.get<ast::StaticVar>(slot.decl);
        check(decl.init.id == ast::NodeId::none && decl.local == index, names[i]);
        if (i != 3) {
          check(slot.type == integer && decl.value == ast::int_value(in, target, integer, expected[i]), names[i]);
          continue;
        }
        check(slot.type == row && in.values.is<ast::VAggregate>(decl.value), text);
        if (!in.values.is<ast::VAggregate>(decl.value)) continue;
        const auto array = in.values.get<ast::VAggregate>(decl.value);
        const auto cells = in.seqs.elements(array.elems);
        check(array.type == row && cells.size() == 3 &&
              cells[0] == ast::int_value(in, target, integer, 12) &&
              cells[1] == ast::int_value(in, target, integer, 2) &&
              cells[2] == ast::int_value(in, target, integer, target.pointer_size), text);
      }
    }
  }

  using enum c23::IntReturnBodyProblem;
  const auto reject = [&](std::string_view source, std::string_view marker, c23::IntReturnBodyProblem reason) {
    const auto bad = pp::preprocess(source, file);
    const auto result = analyze(bad.region);
    const auto* error = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
    check(bad.diags.empty() && error && has_return_problem(*error, reason) &&
          bad.region.site(result.error().at.offset).offset == source.find(marker), source);
  };
  reject("void f(void) { static int n = sizeof later; int later; }", "later", nonconstant_static_initializer);
  reject("extern int a[]; void f(void) { static int n = sizeof a; } int a[3];",
         "a;", unsupported_local_initializer);
  reject("void f(void) { static int a[sizeof missing]; }", "missing", expected_static_array_bound);
  reject("void f(void) { static int a[1] = {sizeof missing}; }", "missing", nonconstant_static_array_initializer);
  reject("void f(int n) { static int k = sizeof n + n; }", "n;", nonconstant_static_initializer);
  reject("void f(void) { int v; static int *p = &v; }", "v; }", unsupported_local_initializer);
}

// N3096 §§6.2.4 and 6.7.10. The null pointer value is shared across types,
// but every static object has its own identity and no runtime initializer.
void static_pointer_objects() {
  constexpr auto file = "/c23-unit/static-pointers.c";
  constexpr std::string_view text =
      "typedef const void *Handle; extern int *root; int *root = {}, count = 1, *const fixed = {}; "
      "static Handle context = {}; "
      "int *exchange(int *next) { static int *saved, hits, *const backup = {}; static Handle local = {}; "
      "int *old = saved; saved = next; { typedef int *P; static P saved; } return old; }";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto input = pp::preprocess(text, file);
  const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                  ast::ItemId{1}, input.region, &arena);
  check(input.diags.empty() && unit && unit->objects.size() == 4 && unit->functions.size() == 1 &&
        unit->functions.front().definition, text);
  if (!unit || unit->objects.size() != 4 || unit->functions.size() != 1 || !unit->functions.front().definition) return;
  sema::Types types(in, target);
  sema::Values values(in, types);
  const auto integer = ast::builtin(in, ast::Builtin::int_);
  const auto pointer = ast::pointer_to(in, integer);
  const auto frozen = ast::with_cv(pointer, ast::Cv::const_);
  const auto handle = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_, ast::Cv::const_));
  const auto null = values.null_pointer(pointer);
  const auto erased = values.null_pointer(handle);
  check(in.values.is<ast::VNullptr>(null) && null == erased, text);
  const std::array file_types{pointer, integer, frozen, handle};
  const std::array file_values{null, ast::int_value(in, target, integer, 1), null, erased};
  constexpr std::array definitions{"root =", "count =", "fixed =", "context ="};
  std::set<ast::EntityId> entities;
  for (unsigned i = 0; i < file_types.size(); ++i) {
    const auto& object = unit->objects[i];
    check(in.canonical(object.type) == file_types[i] && entities.insert(object.entity).second &&
          object.linkage == (i == 3 ? ast::Linkage::internal : ast::Linkage::external) &&
          !object.first_tentative && object.initializer && object.initializer->value == file_values[i] &&
          input.region.site(object.initializer->definition_token).offset == text.find(definitions[i]), text);
  }
  const auto& fn = *unit->functions.front().definition;
  const auto slots = in.seqs.elements(fn.body.locals);
  constexpr std::array indices{1u, 2u, 3u, 4u, 6u};
  constexpr std::array names{"saved,", "hits,", "backup =", "local =", "saved; }"};
  const std::array local_types{pointer, integer, frozen, handle, pointer};
  const std::array local_values{null, ast::int_value(in, target, integer, 0), null, erased, null};
  check(slots.size() == 7 && fn.static_locals.size() == indices.size(), text);
  if (slots.size() != 7 || fn.static_locals.size() != indices.size()) return;
  for (unsigned i = 0; i < indices.size(); ++i) {
    const auto& slot = slots[indices[i]];
    const auto [index, token] = fn.static_locals[i];
    check(index == indices[i] && input.region.site(token).offset == text.find(names[i]) &&
          in.canonical(slot.type) == local_types[i] && slot.entity != ast::EntityId::none &&
          entities.insert(slot.entity).second && !(slot.flags & ast::local_flag::indeterminate) &&
          in.ast.is<ast::StaticVar>(slot.decl), text);
    if (!in.ast.is<ast::StaticVar>(slot.decl)) continue;
    const auto decl = in.ast.get<ast::StaticVar>(slot.decl);
    check(decl.local == index && decl.value == local_values[i] && decl.init.id == ast::NodeId::none, text);
  }
  const auto old = in.ast.get<ast::LocalVar>(slots[5].decl);
  const auto read = in.ast.get<ast::ImplicitConversion>(old.init.id);
  const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
  check(stmts.size() == 6, text);
  if (stmts.size() != 6) return;
  const auto discard = in.ast.get<ast::ImplicitConversion>(in.ast.get<ast::ExprStmt>(stmts[3].id).expr.id);
  const auto store = in.ast.get<ast::ScalarAssign>(discard.operand.id);
  check(read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
        in.ast.get<ast::LocalRef>(read.operand.id).local == 1 && in.ast.get<ast::LocalRef>(store.lhs.id).local == 1,
        "load the persistent pointer before updating the same slot");

  // N3096 §§6.3.2.3, 6.6 and 6.7.10. File and block statics
  // have the same null image after the initializer's assignment conversion.
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  for (const auto expression : {"0", "{0}", "((0UL))", "nullptr", "{(nullptr),}", "5UL - 5UL",
                                "0 ? 1 / 0 : 0", "(void *)0", "{((void *)(3 - 3)),}", "(int *)0",
                                "(P)0", "((P)(void *)0)"}) {
    const auto code = std::format(
        "typedef int *P; int scalar, *object = {0}; static const int *view = {0}; "
        "void f(void) {{ static int *p = {0}; static P q = {0}; }}", expression);
    const auto tokens = pp::preprocess(session, code, file);
    const auto parsed = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                      ast::ItemId{1}, tokens.region, &arena);
    check(tokens.diags.empty() && parsed && parsed->objects.size() == 3 && parsed->functions.size() == 1 &&
          parsed->functions.front().definition, code);
    if (!parsed || parsed->objects.size() != 3 || parsed->functions.size() != 1 ||
        !parsed->functions.front().definition) continue;
    const auto& object = parsed->objects[1];
    const auto& view = parsed->objects[2];
    check(object.type == pointer && object.linkage == ast::Linkage::external && !object.first_tentative &&
          object.initializer && object.initializer->value == null &&
          tokens.region.site(object.initializer->definition_token).offset == code.find("object"), code);
    check(view.type == ast::pointer_to(in, ast::with_cv(integer, ast::Cv::const_)) &&
          view.linkage == ast::Linkage::internal && view.initializer && view.initializer->value == null, code);
    const auto& definition = *parsed->functions.front().definition;
    const auto locals = in.seqs.elements(definition.body.locals);
    check(locals.size() == 2 && definition.static_locals.size() == 2, code);
    for (const auto& slot : locals) {
      check(in.canonical(slot.type) == pointer && in.ast.is<ast::StaticVar>(slot.decl), code);
      if (!in.ast.is<ast::StaticVar>(slot.decl)) continue;
      const auto decl = in.ast.get<ast::StaticVar>(slot.decl);
      check(decl.value == null && decl.init.id == ast::NodeId::none, code);
    }
  }
}

// N3096 §§6.6 and 6.7.10. A file address constant names the object,
// independently of the destination pointer's qualifiers and spelling.
void file_pointer_addresses() {
  constexpr auto file = "/c23-unit/file-address.c";
  constexpr std::string_view text =
      "int n, *head = &n; const int *again = &(n); "
      "typedef const unsigned short *View; extern unsigned short external; View view = {(&external),}; "
      "static const int local = 3; static const void *opaque = &local;";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto input = pp::preprocess(text, file);
  const auto analyze = [&](ast::Fp128 owner) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, owner,
                                         ast::ItemId{1}, input.region, &arena);
  };
  const auto left = analyze(ast::seed(file));
  const auto right = analyze(ast::seed("/c23-unit/other-address.c"));
  check(input.diags.empty() && left && right && left->objects.size() == 7 && right->objects.size() == 7, text);
  if (!left || !right || left->objects.size() != 7 || right->objects.size() != 7) return;
  const auto path = in.intern_seq(std::span<const ast::u32>{});
  const auto address = [&](ast::EntityId entity) {
    return in.intern_value(ast::VLvalue{in.intern_value(ast::VEntity{entity}), path, 0});
  };
  using B = ast::Builtin;
  const auto integer = ast::builtin(in, B::int_);
  for (const auto* unit : {&*left, &*right}) {
    const auto& objects = unit->objects;
    check(objects[0].first_tentative == objects[0].first_token && !objects[0].initializer &&
          objects[3].linkage == ast::Linkage::external && !objects[3].first_tentative && !objects[3].initializer &&
          objects[5].linkage == ast::Linkage::internal && objects[5].initializer, text);
    const auto verify = [&](unsigned index, unsigned base, ast::QualType pointee, std::string_view site) {
      const auto& entry = objects[index];
      check(in.canonical(entry.type) == ast::pointer_to(in, pointee) && !entry.first_tentative &&
            entry.initializer && entry.initializer->value == address(objects[base].entity) &&
            input.region.site(entry.initializer->definition_token).offset == text.find(site), text);
    };
    verify(1, 0, integer, "head =");
    verify(2, 0, ast::with_cv(integer, ast::Cv::const_), "again =");
    verify(4, 3, ast::builtin(in, B::unsigned_short, ast::Cv::const_), "view =");
    verify(6, 5, ast::builtin(in, B::void_, ast::Cv::const_), "opaque =");
  }
  check(left->objects[0].entity == right->objects[0].entity && left->objects[3].entity == right->objects[3].entity &&
        left->objects[5].entity != right->objects[5].entity, "internal address bases belong to the current owner");
}

// N3096 §§6.6, 6.7.6.1 and 6.7.8. Qualifiers belong to the pointer
// level where they were written, including beneath a function result.
void file_nested_pointers() {
  constexpr auto file = "/c23-unit/file-nested.c";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  constexpr std::string_view text =
      "typedef int Base; typedef Base **Pair; typedef int *P; typedef P *Alias; "
      "extern Alias object; int **object; static int *p, **q = &p, *const *r = &p; "
      "Pair get(void); int **get(void) { return q; } "
      "int *const *view(void) { return &p; } Alias relay(void) { return get(); }";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->objects.size() == 4 && unit->functions.size() == 4, text);
  const auto integer = ast::builtin(in, ast::Builtin::int_);
  const auto pointer = ast::pointer_to(in, integer);
  const auto pair = ast::pointer_to(in, pointer);
  const auto view = ast::pointer_to(in, ast::with_cv(pointer, ast::Cv::const_));
  if (unit && unit->objects.size() == 4 && unit->functions.size() == 4) {
    const auto& object = unit->objects.front();
    check(in.canonical(object.type) == pair && object.linkage == ast::Linkage::external &&
          !object.initializer && object.first_tentative &&
          input.region.site(object.first_token).offset == text.find("object") &&
          input.region.site(*object.first_tentative).offset == text.rfind("object"), text);
    const auto& p = unit->objects[1];
    check(p.type == pointer && p.linkage == ast::Linkage::internal && p.first_tentative == p.first_token, text);
    const auto base = in.intern_value(ast::VEntity{p.entity});
    const auto path = in.intern_seq(std::span<const ast::u32>{});
    const auto address = in.intern_value(ast::VLvalue{base, path, 0});
    for (unsigned i : {2u, 3u}) {
      const auto& entry = unit->objects[i];
      check(entry.type == (i == 2 ? pair : view) && entry.linkage == ast::Linkage::internal &&
            entry.initializer && entry.initializer->value == address &&
            input.region.site(entry.initializer->definition_token).offset == text.find(i == 2 ? "q =" : "r ="), text);
    }
    const auto& functions = unit->functions;
    check(functions[0].declaration.entity == functions[1].declaration.entity &&
          in.types.is<ast::STypedef>(functions[0].written_return_type) &&
          in.types.is<ast::STypedef>(functions[3].written_return_type), text);
    for (unsigned i = 0; i < functions.size(); ++i) {
      const auto result = i == 2 ? view : pair;
      check(in.canonical(functions[i].written_return_type) == result &&
            in.types.get<ast::TFunction>(functions[i].declaration.type).ret == result, text);
    }
    check(functions[1].definition && functions[2].definition && functions[3].definition, text);
    if (functions[3].definition) {
      const auto call = in.ast.get<ast::Call>(returned_expression(in, *functions[3].definition));
      check(call.function == functions[0].declaration.entity && in.canonical(call.info.type) == pair, text);
    }
  }

  using Problem = c23::TranslationUnitProblem;
  auto deepest = integer;
  for (unsigned i = 0; i < 128; ++i) deepest = ast::pointer_to(in, deepest);
  for (const bool alias : {false, true}) {
    const auto prefix = alias ? "typedef int *P; " : "";
    const auto base = alias ? "P" : "int";
    const auto stars = std::string(alias ? 127 : 128, '*');
    const auto code = std::format("{0}typedef {1} {2}Deep; {1} {2}object; Deep object; {1} {2}get(void);",
                                  prefix, base, stars);
    const auto tokens = pp::preprocess(code, file);
    const auto accepted = analyze(tokens.region);
    check(tokens.diags.empty() && accepted && accepted->objects.size() == 1 && accepted->functions.size() == 1 &&
          in.canonical(accepted->objects.front().type) == deepest &&
          in.canonical(accepted->functions.front().written_return_type) == deepest, code);
    for (const auto suffix : {"object;", "get(void);", "Deep;"}) {
      const bool is_alias = std::string_view(suffix) == "Deep;";
      const auto bad = std::format("{}{}{} {}*{}", prefix, is_alias ? "typedef " : "", base, stars, suffix);
      const auto source = pp::preprocess(bad, file);
      const auto rejected = analyze(source.region);
      const auto* reason = rejected ? nullptr : std::get_if<Problem>(&rejected.error().failure);
      check(source.diags.empty() && reason &&
            *reason == (is_alias ? Problem::unsupported_typedef_declarator : Problem::unsupported_declarator) &&
            source.region.site(rejected.error().at.offset).offset == bad.rfind('*'), bad);
    }
  }
}

// N3096 §§6.3.2.1, 6.4.5 and 6.6. Decay names the first element
// without reading it. A named array and an identical literal have distinct bases.
void static_pointer_decay() {
  constexpr auto file = "/c23-unit/static-decay.c";
  constexpr std::string_view text =
      "extern int numbers[]; const int *first = (numbers); "
      "static const unsigned short words[2] = {3, 4}; const void *table = words; "
      R"(static char bytes[] = "A\0B", *named = bytes; char *literal = "A\0B"; )"
      R"(void f(void) { static const char *local = {"A\0" "B",}; })";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto input = pp::preprocess(text, file);
  const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                  ast::ItemId{1}, input.region, &arena);
  check(input.diags.empty() && unit && unit->objects.size() == 7 && unit->functions.size() == 1 &&
        unit->functions.front().definition, text);
  if (!unit || unit->objects.size() != 7 || unit->functions.size() != 1 || !unit->functions.front().definition) return;
  const auto path = in.intern_seq(std::span<const ast::u32>{});
  const auto address = [&](ast::ConstId base) {
    return in.intern_value(ast::VLvalue{base, path, 0});
  };
  const auto verify = [&](unsigned index, ast::QualType pointee, ast::ConstId base, std::string_view site) {
    const auto& object = unit->objects[index];
    check(object.type == ast::pointer_to(in, pointee) && object.initializer &&
          object.initializer->value == address(base) &&
          input.region.site(object.initializer->definition_token).offset == text.find(site), text);
  };
  using B = ast::Builtin;
  const auto character = ast::builtin(in, B::char_);
  const auto entity = [&](unsigned index) { return in.intern_value(ast::VEntity{unit->objects[index].entity}); };
  verify(1, ast::builtin(in, B::int_, ast::Cv::const_), entity(0), "first");
  verify(3, ast::builtin(in, B::void_, ast::Cv::const_), entity(2), "table");
  verify(5, character, entity(4), "named");
  constexpr std::array<ast::u32, 4> units{'A', 0, 'B', 0};
  const auto type = ast::array_of(in, target, character, ast::int_value(in, target, target.size_type, units.size()));
  const auto string = in.intern_value(ast::VString{type, in.intern_seq(std::span<const ast::u32>(units))});
  verify(6, character, string, "literal");
  const auto& fn = *unit->functions.front().definition;
  const auto slots = in.seqs.elements(fn.body.locals);
  check(slots.size() == 1 && fn.static_locals.size() == 1 && in.ast.is<ast::StaticVar>(slots.front().decl), text);
  if (slots.size() != 1 || fn.static_locals.size() != 1 || !in.ast.is<ast::StaticVar>(slots.front().decl)) return;
  const auto [index, token] = fn.static_locals.front();
  const auto decl = in.ast.get<ast::StaticVar>(slots.front().decl);
  check(index == 0 && input.region.site(token).offset == text.find("local") &&
        slots.front().type == ast::pointer_to(in, ast::with_cv(character, ast::Cv::const_)) &&
        decl.value == address(string) && decl.init.id == ast::NodeId::none, text);
}

// N3096 §§6.5.2.1, 6.5.3.2, 6.5.6 and 6.6. Keep one base,
// a final element index and a byte displacement for each relocation.
void static_address_offsets() {
  constexpr auto file = "/c23-unit/address-offsets.c";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  constexpr std::string_view text =
      "int a[4]; int *p = a + 1, *q = &a[1], *end = &a[4], *back = (a + 4) - 3;\n"
      "int *first = &*(a + 2 - 2);\n"
      "int n; int *past = &n + 1, *scalar = &n + 1 - 1;\n"
      "static const unsigned short words[4] = {1, 2};\n"
      "const unsigned short *view = {(1 + 2) + words,};\n"
      R"(const char *text = "A\0" "B" + 3; )"
      "extern int unknown[]; int *direct = unknown, *zero = unknown + 0;\n"
      "void f(void) { static const int *local = a + sizeof a / sizeof a[0] - 3; }";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->objects.size() == 15 &&
        unit->functions.size() == 1 && unit->functions.front().definition, text);
  if (unit && unit->objects.size() == 15) {
    const auto entity = [&](unsigned index) { return in.intern_value(ast::VEntity{unit->objects[index].entity}); };
    const auto address = [&](ast::ConstId base, std::int64_t offset, std::optional<ast::u32> index = {}) {
      const auto path = index ? std::span<const ast::u32>(&*index, 1) : std::span<const ast::u32>{};
      return in.intern_value(ast::VLvalue{base, in.intern_seq(path), offset});
    };
    using B = ast::Builtin;
    const auto integer = ast::builtin(in, B::int_);
    const auto character = ast::builtin(in, B::char_);
    const auto verify = [&](unsigned index, ast::QualType element, ast::ConstId expected, std::string_view marker) {
      const auto& object = unit->objects[index];
      check(object.type == ast::pointer_to(in, element) && object.initializer &&
            object.initializer->value == expected &&
            input.region.site(object.initializer->definition_token).offset == text.find(marker), marker);
    };
    const auto second = address(entity(0), 4, 1);
    verify(1, integer, second, "p =");
    verify(2, integer, second, "q =");
    verify(3, integer, address(entity(0), 16, 4), "end =");
    verify(4, integer, second, "back =");
    verify(5, integer, address(entity(0), 0, 0), "first =");
    verify(7, integer, address(entity(6), 4), "past =");
    verify(8, integer, address(entity(6), 0), "scalar =");
    verify(10, ast::builtin(in, B::unsigned_short, ast::Cv::const_), address(entity(9), 6, 3), "view =");
    constexpr std::array<ast::u32, 4> units{'A', 0, 'B', 0};
    const auto type = ast::array_of(in, target, character, ast::int_value(in, target, target.size_type, units.size()));
    const auto literal = in.intern_value(ast::VString{type, in.intern_seq(std::span<const ast::u32>(units))});
    verify(11, ast::with_cv(character, ast::Cv::const_), address(literal, 3, 3), "text =");
    verify(13, integer, address(entity(12), 0), "direct =");
    verify(14, integer, address(entity(12), 0, 0), "zero =");
    if (unit->functions.size() == 1 && unit->functions.front().definition) {
      const auto& fn = *unit->functions.front().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      check(slots.size() == 1 && slots.front().type == ast::pointer_to(in, ast::with_cv(integer, ast::Cv::const_)) &&
            in.ast.is<ast::StaticVar>(slots.front().decl), text);
      if (slots.size() == 1 && in.ast.is<ast::StaticVar>(slots.front().decl)) {
        const auto local = in.ast.get<ast::StaticVar>(slots.front().decl);
        check(local.value == second && local.init.id == ast::NodeId::none,
              "block and file initializers share the same constant address without a runtime load");
      }
    }
  }

  // A local may supply its type to an unevaluated operand while the
  // actual relocation must still name an object of static duration.
  constexpr std::string_view shadow =
      "int base[8]; char width; void f(void) { short width; "
      "static int *p = base + sizeof width; static int *q = base + sizeof(char[sizeof width]); }";
  const auto tokens = pp::preprocess(shadow, file);
  const auto scoped = analyze(tokens.region);
  check(tokens.diags.empty() && scoped && scoped->objects.size() == 2 &&
        scoped->functions.size() == 1 && scoped->functions.front().definition, shadow);
  if (scoped && scoped->objects.size() == 2 && scoped->functions.size() == 1 && scoped->functions.front().definition) {
    const auto slots = in.seqs.elements(scoped->functions.front().definition->body.locals);
    const auto base = in.intern_value(ast::VEntity{scoped->objects.front().entity});
    constexpr std::array<ast::u32, 1> indices{2};
    const auto path = in.intern_seq(std::span<const ast::u32>(indices));
    const auto expected = in.intern_value(ast::VLvalue{base, path, 8});
    check(slots.size() == 3, shadow);
    if (slots.size() == 3) {
      for (unsigned i : {1u, 2u}) {
        const auto pointer = in.ast.get<ast::StaticVar>(slots[i].decl);
        check(pointer.value == expected && pointer.init.id == ast::NodeId::none, shadow);
      }
    }
  }

  // Implementation guards. An invalid intermediate move cannot be
  // repaired by folding the whole expression into one final displacement.
  for (const auto& [source, marker, detail] : std::array{
           std::tuple{"int a[4]; int *p = a + (2 + 3) - 1;", "(2", "outside the object"},
           std::tuple{"int a[4]; int *p = a - 1 + 1;", "1 +", "outside the object"},
           std::tuple{"int n; int *p = &n + 2;", "2;", "outside the object"},
           std::tuple{"extern int a[]; int *p = a + 1; int a[4];", "1;", "unknown array bound"},
           std::tuple{"int k, a[4]; int *p = &a[k];", "k]", "integer constant expression"},
           std::tuple{"extern char a[4294967297ULL]; char *p = a + 4294967296ULL;", "4294967296", "path index"}}) {
    const auto bad = pp::preprocess(source, file);
    const auto result = analyze(bad.region);
    const auto* error = result ? nullptr : std::get_if<c23::ObjectInitializerError>(&result.error().failure);
    check(bad.diags.empty() && error && error->detail.contains(detail) &&
          bad.region.site(result.error().at.offset).offset == std::string_view(source).find(marker), source);
  }
}

// N3096 §§6.3.2.1, 6.6, 6.7.10 and 6.9.2. A table holds static
// addresses and null values with independent slot and pointee qualifiers.
void static_pointer_tables() {
  using B = ast::Builtin;
  constexpr auto file = "/c23-unit/static-pointer-tables.c";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  const auto pointer = ast::pointer_to(in, ast::builtin(in, B::int_));
  const auto character = ast::builtin(in, B::char_);
  const auto chars = ast::pointer_to(in, character);
  const auto string = ast::pointer_to(in, ast::with_cv(character, ast::Cv::const_));
  const auto array = [&](ast::QualType element, unsigned count) {
    return ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, count));
  };
  sema::Types types(in, target);
  sema::Values values(in, types);
  const auto null = values.null_pointer(pointer);
  const auto image = [&](ast::ConstId id, ast::QualType type, std::initializer_list<ast::ConstId> expected) {
    check(id != ast::ConstId::none && in.values.is<ast::VAggregate>(id), "retain the complete static pointer image");
    if (id == ast::ConstId::none || !in.values.is<ast::VAggregate>(id)) return;
    const auto value = in.values.get<ast::VAggregate>(id);
    check(in.canonical(value.type) == type && std::ranges::equal(in.seqs.elements(value.elems), expected),
          "each pointer slot retains its base, path and displacement or the shared null pointer value");
  };

  constexpr std::string_view text =
      "int value, data[3]; extern int *entries[5]; "
      "int *entries[] = {[2] = &value, [2] = data + 2, &value, [0] = nullptr}; "
      R"(static const char *const labels[] = {"A\0" "B" + 2, [2] = 0}; )"
      "int f(void) { typedef int *P; static P a[2]; static long *b[1] = {}; "
      "static P local[] = {[2] = &data[2], &value, [4] = 1 - 1}; "
      R"(static const char *names[] = {"A\0B" + 2, nullptr}; )"
      "entries[1] = &value; return names[0][0] + *local[3]; }";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->objects.size() == 4 && unit->functions.size() == 1 &&
        unit->functions.front().definition, text);
  if (unit && unit->objects.size() == 4 && unit->functions.size() == 1 && unit->functions.front().definition) {
    const auto& entries = unit->objects[2];
    const auto& labels = unit->objects[3];
    const auto empty = in.intern_seq(std::span<const ast::u32>{});
    constexpr std::array<ast::u32, 1> index{2};
    const auto path = in.intern_seq(std::span<const ast::u32>(index));
    const auto entity = [&](unsigned i) { return in.intern_value(ast::VEntity{unit->objects[i].entity}); };
    const auto scalar = in.intern_value(ast::VLvalue{entity(0), empty, 0});
    const auto last = in.intern_value(ast::VLvalue{entity(1), path, 8});
    constexpr std::array<ast::u32, 4> bytes{'A', 0, 'B', 0};
    const auto literal = in.intern_value(ast::VString{array(character, 4), in.intern_seq(std::span<const ast::u32>(bytes))});
    const auto suffix = in.intern_value(ast::VLvalue{literal, path, 2});
    check(entries.linkage == ast::Linkage::external && entries.type == array(pointer, 5) &&
          entries.first_bound == entries.first_token && entries.initializer &&
          input.region.site(entries.initializer->definition_token).offset == text.find("entries[]"), text);
    check(labels.linkage == ast::Linkage::internal && labels.type == array(ast::with_cv(string, ast::Cv::const_), 3) &&
          labels.first_bound == labels.first_token && labels.initializer, text);
    if (entries.initializer) image(entries.initializer->value, entries.type, {null, null, last, scalar, null});
    if (labels.initializer) image(labels.initializer->value, labels.type, {suffix, null, null});
    const auto& fn = *unit->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const std::array expected{array(pointer, 2), array(ast::pointer_to(in, ast::builtin(in, B::long_)), 1),
                              array(pointer, 5), array(string, 2)};
    check(slots.size() == expected.size() && fn.static_locals.size() == expected.size(), text);
    if (slots.size() == expected.size()) {
      for (unsigned i = 0; i < expected.size(); ++i) {
        check(in.canonical(slots[i].type) == expected[i] && in.ast.is<ast::StaticVar>(slots[i].decl), text);
        if (!in.ast.is<ast::StaticVar>(slots[i].decl)) continue;
        const auto decl = in.ast.get<ast::StaticVar>(slots[i].decl);
        check(decl.local == i && decl.init.id == ast::NodeId::none, text);
        if (i == 0) image(decl.value, expected[i], {null, null});
        if (i == 1) image(decl.value, expected[i], {null});
        if (i == 2) image(decl.value, expected[i], {null, null, last, scalar, null});
        if (i == 3) image(decl.value, expected[i], {suffix, null});
      }
    }
  }

  constexpr std::string_view braced =
      "int n; int *items[] = {{}, [2] = {&n,}, {nullptr}}; "
      "void f(void) { static int *local[] = {{0}, {}, {&n}, {}}; }";
  const auto braces = pp::preprocess(braced, file);
  const auto pointers = analyze(braces.region);
  check(braces.diags.empty() && pointers && pointers->objects.size() == 2 && pointers->objects[1].initializer &&
        pointers->functions.size() == 1 && pointers->functions.front().definition, braced);
  if (pointers && pointers->objects.size() == 2 && pointers->objects[1].initializer &&
      pointers->functions.size() == 1 && pointers->functions.front().definition) {
    const auto base = in.intern_value(ast::VEntity{pointers->objects[0].entity});
    const auto address = in.intern_value(ast::VLvalue{base, in.intern_seq(std::span<const ast::u32>{}), 0});
    const auto expected = pointers->objects[1].initializer->value;
    image(expected, array(pointer, 4), {null, null, address, null});
    const auto slots = in.seqs.elements(pointers->functions.front().definition->body.locals);
    check(slots.size() == 1 && in.ast.get<ast::StaticVar>(slots.front().decl).value == expected, braced);
  }

  constexpr std::string_view storage =
      "extern char *unknown[]; extern char *zero[2] = {}; extern char *const frozen[2] = {0}; "
      "int *plain[2]; static int *private_slots[2]; extern int *private_slots[]; int *one[];";
  const auto tokens = pp::preprocess(storage, file);
  const auto tables = analyze(tokens.region);
  check(tokens.diags.empty() && tables && tables->objects.size() == 6, storage);
  if (tables && tables->objects.size() == 6) {
    const auto& objects = tables->objects;
    check(!objects[0].first_bound && !objects[0].initializer && !objects[0].first_tentative &&
          objects[0].type == ast::array_of(in, target, chars), storage);
    check(objects[1].type == array(chars, 2) && objects[1].initializer &&
          objects[1].initializer->value == ast::ConstId::none, storage);
    check(objects[2].type == array(ast::with_cv(chars, ast::Cv::const_), 2) && objects[2].initializer, storage);
    if (objects[2].initializer) image(objects[2].initializer->value, objects[2].type, {null, null});
    for (unsigned i : {3u, 4u, 5u}) {
      check(objects[i].type == array(pointer, i == 5 ? 1 : 2) && !objects[i].initializer &&
            objects[i].first_tentative == objects[i].first_token &&
            objects[i].linkage == (i == 4 ? ast::Linkage::internal : ast::Linkage::external), storage);
    }
  }

  using File = c23::TranslationUnitProblem;
  for (const auto& [source, marker, reason] : std::array{
           std::tuple{"static int *a[];", "[", File::incomplete_internal_tentative_array},
           std::tuple{"int *a[] = {};", "{", File::empty_initializer_for_incomplete_array},
           std::tuple{"int *a[1] = {nullptr, 0};", "0", File::excess_array_initializer_elements},
           std::tuple{"const int n = 1; int *a[] = {&n};", "&", File::unsupported_object_initializer},
           std::tuple{"int *a[] = {1};", "1", File::unsupported_object_initializer},
           std::tuple{"int *p; int *a[] = {[0] = p, [0] = 0};", "p,", File::unsupported_object_initializer}}) {
    const auto bad = pp::preprocess(source, file);
    const auto result = analyze(bad.region);
    const auto* error = result ? nullptr : std::get_if<File>(&result.error().failure);
    check(bad.diags.empty() && error && *error == reason &&
          bad.region.site(result.error().at.offset).offset == std::string_view(source).find(marker), source);
  }
}

// N3096 §§6.2.1, 6.2.4 and 6.6. Lookup in a block still observes
// shadowing when the initializer must denote a static-storage address.
void block_static_file_addresses() {
  constexpr auto file = "/c23-unit/block-address.c";
  constexpr ast::ItemId item{1};
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
  };
  constexpr std::string_view text =
      "static int number; int data[2]; extern const unsigned short limit; "
      "void f(void) { { int number = 1; typedef short data; } "
      "static int *scalar = &number, *array = data; static const int *view = {(data),}; "
      "static const void *opaque = (&limit); }";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->objects.size() == 3 && unit->functions.size() == 1 &&
        unit->functions.front().definition, text);
  if (unit && unit->objects.size() == 3 && unit->functions.size() == 1 && unit->functions.front().definition) {
    const auto& fn = *unit->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto path = in.intern_seq(std::span<const ast::u32>{});
    const std::array pointees{integer, integer, ast::with_cv(integer, ast::Cv::const_),
                              ast::builtin(in, ast::Builtin::void_, ast::Cv::const_)};
    constexpr std::array bases{0u, 1u, 1u, 2u};
    constexpr std::array names{"scalar =", "array =", "view =", "opaque ="};
    check(slots.size() == 5 && fn.static_locals.size() == 4, text);
    if (slots.size() == 5 && fn.static_locals.size() == 4) {
      for (unsigned i = 0; i < bases.size(); ++i) {
        const auto [index, token] = fn.static_locals[i];
        const auto& slot = slots[i + 1];
        const auto base = in.intern_value(ast::VEntity{unit->objects[bases[i]].entity});
        const auto address = in.intern_value(ast::VLvalue{base, path, 0});
        check(index == i + 1 && input.region.site(token).offset == text.find(names[i]) &&
              slot.type == ast::pointer_to(in, pointees[i]) && in.ast.is<ast::StaticVar>(slot.decl), text);
        if (!in.ast.is<ast::StaticVar>(slot.decl)) continue;
        const auto decl = in.ast.get<ast::StaticVar>(slot.decl);
        check(decl.local == index && decl.value == address && decl.init.id == ast::NodeId::none, text);
      }
    }
  }

  // N3096 §§6.2.1, 6.2.4, 6.6. An earlier declarator in the same
  // declaration is visible. Each shadowing object owns a distinct address
  // even when the stored values are identical.
  constexpr std::string_view local =
      "int n; void f(int arg) { static int *before = &n; "
      "static int n = 7, *p = &n; static int **indirect = &p; "
      "static int a[] = {1, 2, 3}; static int *first = a, *end = a + 3; "
      "{ static int n = 7, *inner = &n; } "
      "static const int *table[] = {&n, a, &a[2], a + 3}; }";
  const auto source = pp::preprocess(local, file);
  const auto scoped = analyze(source.region);
  check(source.diags.empty() && scoped && scoped->objects.size() == 1 && scoped->functions.size() == 1 &&
        scoped->functions.front().definition, local);
  if (scoped && scoped->objects.size() == 1 && scoped->functions.size() == 1 && scoped->functions.front().definition) {
    const auto& fn = *scoped->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    check(slots.size() == 11 && fn.static_locals.size() == 10, local);
    if (slots.size() == 11 && fn.static_locals.size() == 10) {
      const auto file_n = scoped->objects.front().entity;
      const auto address = [&](ast::EntityId entity, std::int64_t bytes = 0, std::optional<ast::u32> index = {}) {
        const auto path = index ? std::span<const ast::u32>(&*index, 1) : std::span<const ast::u32>{};
        return in.intern_value(ast::VLvalue{in.intern_value(ast::VEntity{entity}), in.intern_seq(path), bytes});
      };
      const auto value = [&](unsigned i) {
        const auto decl = in.ast.get<ast::StaticVar>(slots[i].decl);
        check(decl.local == i && decl.init.id == ast::NodeId::none, local);
        return decl.value;
      };
      const auto outer = address(slots[2].entity);
      const auto inner = address(slots[8].entity);
      const auto first = address(slots[5].entity);
      const auto end = address(slots[5].entity, 12, 3);
      check(value(1) == address(file_n) && value(2) == value(8) && value(3) == outer && value(9) == inner &&
            value(1) != outer && value(1) != inner && outer != inner, local);
      check(value(4) == address(slots[3].entity) && value(6) == first && value(7) == end, local);
      const auto table = in.values.get<ast::VAggregate>(value(10));
      const std::array expected{outer, first, address(slots[5].entity, 8, 2), end};
      check(table.type == slots[10].type && std::ranges::equal(in.seqs.elements(table.elems), expected),
            "after the inner block, the table captures the outer scalar and the completed array");
    }
  }

  using enum c23::IntReturnBodyProblem;
  const auto reject = [&](std::string_view code, std::string_view marker, c23::IntReturnBodyProblem reason) {
    const auto tokens = pp::preprocess(code, file);
    const auto result = analyze(tokens.region);
    const auto* error = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
    check(tokens.diags.empty() && error && has_return_problem(*error, reason) && result.error().at.item == item &&
          tokens.region.site(result.error().at.offset).offset == code.rfind(marker), code);
  };
  for (const auto code : {"int n; void f(int n) { static int *p = &n; }",
                          "int n; void f(void) { int n; static int *p = &n; }",
                          "int n; void f(void) { typedef int n; static int *p = &n; }",
                          "void f(void) { static void *n = &n; }",
                          "int n; void f(void) { static int *n = &n; }"})
    reject(code, "n;", unsupported_local_initializer);
  reject("int a[2]; void f(void) { int a[2]; static int *p = a; }", "a;", nonconstant_static_initializer);
  reject("int a[2]; void f(void) { static int *a = a; }", "a;", nonconstant_static_initializer);
  reject("const int n = 1; void f(void) { static int *p = &n; }", "&", unsupported_local_initializer);
  reject("int n, *q = &n; void f(void) { static int *p = q; }", "q;", unsupported_local_initializer);
  reject("void f(void) { static int n; { int n; static int *p = &n; } }", "n;", unsupported_local_initializer);
  reject("void f(void) { static int a[2]; { int a[2]; static int *p = a; } }", "a;", nonconstant_static_initializer);
  reject("void f(void) { static int n, *p = &n, *q = p; }", "p;", unsupported_local_initializer);
  reject("void f(void) { static int a[3]; static int *p = a + 4; }", "4;", nonconstant_address_initializer);
  reject("void f(void) { static int a[3]; static int *p = a + (2 + 2) - 1; }", "(2", nonconstant_address_initializer);
}

// N3096 §§6.2.4, 6.7.10. Each declaration owns its static storage,
// even when the complete constant value is shared with a shadowing array.
void static_local_arrays() {
  using B = ast::Builtin;
  constexpr auto file = "/c23-unit/static-local-arrays.c";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  for (const auto& [spelling, kind] : std::array{
           std::pair{"bool", B::bool_}, std::pair{"char", B::char_},
           std::pair{"signed char", B::signed_char}, std::pair{"unsigned char", B::unsigned_char},
           std::pair{"short", B::short_}, std::pair{"unsigned short", B::unsigned_short},
           std::pair{"int", B::int_}, std::pair{"unsigned", B::unsigned_int}, std::pair{"long", B::long_},
           std::pair{"unsigned long", B::unsigned_long}, std::pair{"long long", B::long_long},
           std::pair{"unsigned long long", B::unsigned_long_long}}) {
    for (const auto& [frozen, alias] : std::array{
             std::pair{false, false}, std::pair{true, false}, std::pair{false, true}, std::pair{true, true}}) {
      const auto text = std::format(
          "typedef {0} Word{1}; int f(void) {{ static {2}Word a{3} = {{-1, 0 ? 1/0 : 256+2,}}, b{4} = {{}}; "
          "{{ static {2}Word a{4}; }} {5} return a[0]; }}", spelling, alias ? "[1+2]" : "", frozen ? "const " : "",
          alias ? "" : "[1+2]", alias ? "" : "[3]", frozen ? "" : "a[0]++;");
      const auto input = pp::preprocess(text, file);
      const auto unit = analyze(input.region);
      check(input.diags.empty() && unit && unit->objects.empty() && unit->functions.size() == 1 &&
            unit->functions.front().definition, text);
      if (!unit || unit->functions.size() != 1 || !unit->functions.front().definition) continue;
      const auto& fn = *unit->functions.front().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      const auto element = ast::builtin(in, kind, frozen ? ast::Cv::const_ : ast::Cv::none);
      const auto bound = ast::int_value(in, target, target.size_type, 3);
      const auto type = ast::array_of(in, target, element, bound);
      if (alias) {
        const auto base = ast::array_of(in, target, ast::builtin(in, kind), bound);
        check(unit->standalone_aliases.size() == 1 && in.canonical(unit->standalone_aliases.front().type) == base,
              "qualifying a static object leaves the original array alias unchanged");
      }
      const std::array sites{text.find(alias ? "a =" : "a[1+2]"), text.find(alias ? "b =" : "b[3]"),
                             text.find(alias ? "a;" : "a[3]")};
      check(slots.size() == sites.size() && fn.static_locals.size() == sites.size(), text);
      if (slots.size() != sites.size() || fn.static_locals.size() != sites.size()) continue;
      std::set<ast::EntityId> entities;
      for (unsigned i = 0; i < slots.size(); ++i) {
        const auto& slot = slots[i];
        const auto [index, token] = fn.static_locals[i];
        check(index == i && input.region.site(token).offset == sites[i] && slot.type == type &&
              slot.entity != ast::EntityId::none && entities.insert(slot.entity).second &&
              !(slot.flags & ast::local_flag::indeterminate) && in.ast.is<ast::StaticVar>(slot.decl), text);
        if (!in.ast.is<ast::StaticVar>(slot.decl)) continue;
        const auto decl = in.ast.get<ast::StaticVar>(slot.decl);
        const bool aggregate = decl.value != ast::ConstId::none && in.values.is<ast::VAggregate>(decl.value);
        check(decl.local == i && decl.init.id == ast::NodeId::none && decl.destructor == ast::EntityId::none &&
              aggregate, text);
        if (!aggregate) continue;
        const auto value = in.values.get<ast::VAggregate>(decl.value);
        const auto elements = in.seqs.elements(value.elems);
        const auto zero = ast::int_value(in, target, kind, 0);
        check(value.type == type && elements.size() == 3 &&
              elements[0] == (i ? zero : ast::int_value(in, target, kind, -1)) &&
              elements[1] == (i ? zero : ast::int_value(in, target, kind, 258)) && elements[2] == zero, text);
      }
    }
  }
  // N3096 §§6.2.4 and 6.7.10. Missing rows and missing scalar
  // elements are initialized recursively, each with its own array type.
  {
    constexpr std::string_view text =
        "unsigned long f(void) { static const int m[2][3]; static const int blank[2][3] = {}; "
        "static const int partial[2][1 + 2] = {{3 * 7}, {}}; "
        "static unsigned char cube[2][2][3] = {{{{258,}, {-1}, {},}, {}},}; "
        "cube[1][0][1] = 4; return sizeof cube; }";
    const auto input = pp::preprocess(text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->objects.empty() && unit->functions.size() == 1 &&
          unit->functions.front().definition, text);
    if (unit && unit->functions.size() == 1 && unit->functions.front().definition) {
      const auto& fn = *unit->functions.front().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      const auto array = [&](ast::QualType element, unsigned count) {
        return ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, count));
      };
      const auto aggregate = [&](ast::QualType type, std::initializer_list<ast::ConstId> elems) {
        return in.intern_value(ast::VAggregate{type, in.intern_seq(std::span<const ast::ConstId>(elems))});
      };
      const auto row = array(ast::builtin(in, B::int_, ast::Cv::const_), 3);
      const auto matrix = array(row, 2);
      const auto zero = ast::int_value(in, target, B::int_, 0);
      const auto empty = aggregate(row, {zero, zero, zero});
      const auto blank = aggregate(matrix, {empty, empty});
      const auto head = aggregate(row, {ast::int_value(in, target, B::int_, 21), zero, zero});
      const auto bytes = array(ast::builtin(in, B::unsigned_char), 3);
      const auto plane = array(bytes, 2);
      const auto cube = array(plane, 2);
      const auto byte = [&](unsigned n) { return ast::int_value(in, target, B::unsigned_char, n); };
      const auto tail = aggregate(bytes, {byte(0), byte(0), byte(0)});
      const auto first = aggregate(bytes, {byte(2), byte(255), byte(0)});
      const auto image = aggregate(cube, {aggregate(plane, {first, tail}), aggregate(plane, {tail, tail})});
      constexpr std::array names{"m[", "blank[", "partial[", "cube["};
      const std::array expected{blank, blank, aggregate(matrix, {head, empty}), image};
      check(slots.size() == expected.size() && fn.static_locals.size() == expected.size(), text);
      if (slots.size() == expected.size() && fn.static_locals.size() == expected.size()) {
        std::set<ast::EntityId> entities;
        for (unsigned i = 0; i < expected.size(); ++i) {
          const auto [index, token] = fn.static_locals[i];
          check(index == i && input.region.site(token).offset == text.find(names[i]) &&
                slots[i].type == (i == 3 ? cube : matrix) && slots[i].entity != ast::EntityId::none &&
                entities.insert(slots[i].entity).second && in.ast.is<ast::StaticVar>(slots[i].decl), text);
          if (!in.ast.is<ast::StaticVar>(slots[i].decl)) continue;
          const auto decl = in.ast.get<ast::StaticVar>(slots[i].decl);
          check(decl.local == i && decl.init.id == ast::NodeId::none && decl.value == expected[i], text);
        }
      }
      check(in.ast.get<ast::Literal>(returned_expression(in, fn)).value ==
            ast::int_value(in, target, target.size_type, 12), text);
    }
  }

  // N3096 §§6.2.4, 6.4.5 and 6.7.10. The decoded bytes belong to the
  // static image. Only an exact fit omits the terminating zero.
  for (const auto& [spelling, kind] : std::array{
           std::pair{"char", B::char_}, std::pair{"signed char", B::signed_char},
           std::pair{"unsigned char", B::unsigned_char}}) {
    for (const bool frozen : {false, true}) {
      const auto text = std::format(
          R"(int f(void) {{ static {}{} a[] = "\200\0" "\377", b[3] = {{"\200\0\377"}}, )"
          R"(c[6] = {{"\200" "\0\377",}}, d[] = {{""}}; {} return sizeof a; }})",
          frozen ? "const " : "", spelling, frozen ? "" : "a[1] = 2;");
      const auto input = pp::preprocess(text, file);
      const auto unit = analyze(input.region);
      check(input.diags.empty() && unit && unit->objects.empty() && unit->functions.size() == 1 &&
            unit->functions.front().definition, text);
      if (!unit || unit->functions.size() != 1 || !unit->functions.front().definition) continue;
      const auto& fn = *unit->functions.front().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      constexpr std::array sizes{4u, 3u, 6u, 1u};
      constexpr std::array names{"a[]", "b[3]", "c[6]", "d[]"};
      constexpr std::array bytes{128, 0, 255, 0, 0, 0};
      const auto element = ast::builtin(in, kind, frozen ? ast::Cv::const_ : ast::Cv::none);
      check(slots.size() == sizes.size() && fn.static_locals.size() == sizes.size(), text);
      if (slots.size() != sizes.size() || fn.static_locals.size() != sizes.size()) continue;
      for (unsigned i = 0; i < sizes.size(); ++i) {
        const auto [index, token] = fn.static_locals[i];
        const auto type = ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, sizes[i]));
        check(index == i && input.region.site(token).offset == text.find(names[i]) && slots[i].type == type &&
              slots[i].entity != ast::EntityId::none && in.ast.is<ast::StaticVar>(slots[i].decl), text);
        if (!in.ast.is<ast::StaticVar>(slots[i].decl)) continue;
        const auto decl = in.ast.get<ast::StaticVar>(slots[i].decl);
        const bool aggregate = decl.value != ast::ConstId::none && in.values.is<ast::VAggregate>(decl.value);
        check(decl.local == i && decl.init.id == ast::NodeId::none && aggregate, text);
        if (!aggregate) continue;
        const auto value = in.values.get<ast::VAggregate>(decl.value);
        const auto elems = in.seqs.elements(value.elems);
        check(value.type == type && elems.size() == sizes[i], text);
        if (elems.size() != sizes[i]) continue;
        for (unsigned j = 0; j < sizes[i]; ++j)
          check(elems[j] == ast::int_value(in, target, kind, sizes[i] == 1 ? 0 : bytes[j]), text);
      }
    }
  }
  constexpr std::string_view strings =
      R"(typedef unsigned char Key[3]; int f(void) { static const Key key = {"\377x"}; )"
      R"(static const unsigned char direct[3] = "\377x"; return key[0] + direct[1]; })";
  const auto source = pp::preprocess(strings, file);
  const auto parsed = analyze(source.region);
  check(source.diags.empty() && parsed && parsed->functions.size() == 1 && parsed->functions.front().definition,
        strings);
  if (parsed && parsed->functions.size() == 1 && parsed->functions.front().definition) {
    const auto slots = in.seqs.elements(parsed->functions.front().definition->body.locals);
    check(slots.size() == 2 && slots[0].type == slots[1].type && slots[0].entity != slots[1].entity &&
          in.ast.is<ast::StaticVar>(slots[0].decl) && in.ast.is<ast::StaticVar>(slots[1].decl) &&
          in.ast.get<ast::StaticVar>(slots[0].decl).value == in.ast.get<ast::StaticVar>(slots[1].decl).value,
          "the alias shares the direct array's typed string image while retaining separate storage");
  }
  using enum c23::IntReturnBodyProblem;
  const auto reject = [&](std::string_view text, std::string_view marker, auto reason) {
    const auto input = pp::preprocess(text, file);
    const auto unit = analyze(input.region);
    const auto* error = unit ? nullptr : std::get_if<c23::IntReturnBodyError>(&unit.error().failure);
    check(input.diags.empty() && error && has_return_problem(*error, reason) &&
          input.region.site(unit.error().at.offset).offset == text.find(marker), text);
  };
  reject("void f(void) { static int a[] = {}; }", "]", expected_static_array_bound);
  reject("void f(void) { static short a[-1]; }", "-", nonpositive_static_array_bound);
  reject("void f(int n) { static int a[n]; }", "n]", expected_static_array_bound);
  reject("void f(int n) { static bool a[2] = {1, n}; }", "n}", nonconstant_static_array_initializer);
  reject("void f(void) { static long a[1] = {3, 4}; }", "4", excess_static_array_initializer_elements);
  reject("void f(int n) { static int a[2] = {[1]=n, [1]=7}; }", "n,", nonconstant_static_array_initializer);
  reject("void f(void) { static unsigned char a[]; }", "]", expected_static_array_bound);
  reject(R"(void f(void) { static char a[2] = {"x\0y"}; })", "\"x", unsupported_local_initializer);
  reject(R"(void f(void) { static short a[2] = "x"; })", "\"x\"", unsupported_local_initializer);
  reject(R"(void f(void) { static signed char a[] = L"x"; })", "L\"", unsupported_local_initializer);
  reject(R"(void f(void) { static const char a[] = "x"; a[0] = 1; })", "[0]", unmodifiable_indexed_target);
  reject("void f(void) { static const int a[2]; a[0] = 1; }", "[0]", unmodifiable_indexed_target);
  reject("typedef int Row[2]; void f(void) { static Row a[0]; }", "0]", nonpositive_static_array_bound);
  reject("typedef int Row[2]; void f(void) { static Row a = {1,2,3}; }", "3", excess_static_array_initializer_elements);
  reject("typedef int Row[2]; void f(int n) { static Row a = {n}; }", "n}", nonconstant_static_array_initializer);
  reject("typedef int Row[2]; void f(void) { static const Row a; a[0] = 1; }", "[0]", unmodifiable_indexed_target);

  reject("void f(void) { static int a[2][1] = {{1, 4}}; }", "4}", excess_static_array_initializer_elements);
  reject("void f(void) { static int a[1][2] = {{1}, {4}}; }", "{4}", excess_static_array_initializer_elements);
  reject("void f(int n) { static int a[2][2] = {{1}, {n}}; }", "n}", nonconstant_static_array_initializer);
  reject("void f(void) { static int a[16384][16384]; }", "16384", dense_static_array_initializer_too_large);
  reject("void f(void) { static int a[][2] = {}; }", "][2]", expected_static_array_bound);
  reject("void f(void) { static int a[][0] = {{1}}; }", "0]", unsupported_local_declarator);
  reject("void f(void) { static int a[2][]; }", "];", unsupported_local_declarator);
  reject("void f(void) { static int a[2][2] = {1, 2, 3, 4, 5}; }", "5}", excess_static_array_initializer_elements);
  reject("void f(int n) { static int a[2][2] = {{1}, 2, n}; }", "n}", nonconstant_static_array_initializer);
  reject("void f(int n) { static int a[2][2] = {[0]={n}, [0]={3}}; }", "n}", nonconstant_static_array_initializer);
  reject("void f(void) { static const int a[2][2]; int *p = a[1]; }", "a[1]", unsupported_local_initializer);
  reject("int f(void) { static const int a[2][2]; return a[1][0] = 4; }", "=",
         c23::IntExpressionProblem::invalid_assignment_target);
  std::string rank = "void f(void) { static int a";
  for (unsigned i = 0; i < 32; ++i) rank += "[1]";
  const auto deepest = pp::preprocess(rank + "; }", file);
  check(deepest.diags.empty() && analyze(deepest.region), "32 dimensions fit a fixed block static array");
  reject(rank + "[2]; }", "[2]", unsupported_local_declarator);

  // Reserve almost the full TU budget without expanding a large initializer.
  const auto available = (ast::u64{1} << 28) - 3 * (target[B::long_long].size + 2 * sizeof(ast::ConstId));
  const auto near_limit = [](ast::u64 bytes) {
    return std::format("static const unsigned char space[{}]; void f(void) {{ static long long a[3]; }}", bytes);
  };
  const auto exact = pp::preprocess(near_limit(available), file);
  check(exact.diags.empty() && analyze(exact.region), "charge the image and both dense sequences for implicit zeros");
  reject(near_limit(available + 1), "3]; }", dense_static_array_initializer_too_large);

  // Static aliases charge the same image budget as direct arrays, independently
  // of the element limit for automatic objects in the same function.
  const auto alias_limit = [](ast::u64 bytes) {
    return std::format("static const unsigned char space[{}]; typedef long long Row[3]; "
                       "void f(void) {{ int scratch[4096]; static Row table; }}", bytes);
  };
  const auto full = pp::preprocess(alias_limit(available), file);
  check(full.diags.empty() && analyze(full.region), "a static alias fits beside a full automatic frame");
  reject(alias_limit(available + 1), "table", dense_static_array_initializer_too_large);
  const auto matrix_space = (ast::u64{1} << 28) - 6 * target[B::int_].size - 2 * sizeof(ast::ConstId) * (2 + 6);
  const auto matrix_limit = [](ast::u64 bytes) {
    return std::format("static const unsigned char space[{}]; void f(void) {{ typedef int Grid[2][3]; "
                       "static Grid table; }}", bytes);
  };
  const auto matrix_input = pp::preprocess(matrix_limit(matrix_space), file);
  check(matrix_input.diags.empty() && analyze(matrix_input.region), "a static alias pays for both rows and leaves");
  reject(matrix_limit(matrix_space + 1), "table", dense_static_array_initializer_too_large);

  // Rebuilding one row needs two more constant handles per cell.
  const auto repeat_space = matrix_space - 3 * 2 * sizeof(ast::ConstId);
  const auto repeat_limit = [](ast::u64 bytes) {
    return std::format("static const unsigned char space[{}]; ", bytes) +
           "void f(void) { static int a[2][3] = {[0]={1}, [0]={2}}; }";
  };
  const auto repeat = pp::preprocess(repeat_limit(repeat_space), file);
  check(repeat.diags.empty() && analyze(repeat.region), "a single replacement row fits exactly");
  reject(repeat_limit(repeat_space + 1), "{2}", dense_static_array_initializer_too_large);


  const auto remaining = (ast::u64{1} << 28) - 3 * (target[B::unsigned_char].size + 2 * sizeof(ast::ConstId));
  const auto inferred = [](ast::u64 bytes) {
    return std::format(R"(static const unsigned char space[{}]; void f(void) {{ static unsigned char a[] = "ab"; }})",
                       bytes);
  };
  const auto fits = pp::preprocess(inferred(remaining), file);
  check(fits.diags.empty() && analyze(fits.region), "an inferred string image includes its terminator");
  reject(inferred(remaining + 1), "\"ab\"", dense_static_array_initializer_too_large);
}

// N3096 §6.9.2/2,5 and N3220 §6.9.3/2,5. A tentative bound is completed only at the end of the TU.
// N3096 §§6.3.1.3, 6.5.3.3 and 6.7.10. Reduction to unsigned short
// can hide a wrong operand type. Check the typed operation separately.
void static_table_initializers() {
  using Problem = c23::TranslationUnitProblem;
  using B = ast::Builtin;
  const auto& target = ast::x86_64_linux;
  constexpr auto file = "/c23-unit/short-table.c";
  ast::Interners in;
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), ast::ItemId{1},
                                         region, &arena);
  };
  struct Operand { std::string_view text; B builtin; ast::u64 magnitude; };
  for (const auto& [text, builtin, magnitude] : std::array{
           Operand{"-1", B::int_, 1}, Operand{"-1U", B::unsigned_int, 1},
           Operand{"+0x10001UL", B::unsigned_long, 65537},
           Operand{"-18446744073709551615ULL", B::unsigned_long_long, std::numeric_limits<ast::u64>::max()}}) {
    const auto input = pp::preprocess(session, text, file);
    ast::Builder builder(in);
    const auto expr = c23::analyze_int_expression(in, builder, target, input.region, 0, 2, std::nullopt, nullptr,
                                                  c23::ExpressionUse::integer_constant);
    const auto type = ast::builtin(in, builtin);
    const auto node = expr ? builder.commit(expr->node) : ast::NodeId::none;
    const bool valid = input.diags.empty() && expr && expr->type == type && in.ast.is<ast::Unary>(node);
    check(valid, text);
    if (!valid) continue;
    const auto unary = in.ast.get<ast::Unary>(node);
    const auto op = text.front() == '-' ? ast::UnaryOp::minus : ast::UnaryOp::plus;
    check(unary.op == op && unary.info.type == type && unary.operand.at == 1 &&
          in.ast.is<ast::Literal>(unary.operand.id) &&
          ast::int_bits(in, in.ast.get<ast::Literal>(unary.operand.id).value) == ast::Bits128{magnitude, 0}, text);
  }

  // N3096 §§6.2.7, 6.7.10 and 6.9.2. Infer the count from the list
  // only if neither declaration supplies a bound.
  struct Bounds { std::string_view prior, written; unsigned count; bool internal = false; };
  for (const auto& [spelling, kind] : std::array{
           std::pair{"int", B::int_}, std::pair{"unsigned int", B::unsigned_int}}) {
    const auto element = ast::builtin(in, kind);
    for (const auto& [prior, written, count, internal] : std::array{
             Bounds{"5", "", 5}, Bounds{"", "5", 5}, Bounds{"", "", 3},
             Bounds{"5", "", 5, true}, Bounds{"", "5", 5, true}, Bounds{"", "", 3, true}}) {
      const auto type = ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, count));
      const auto prefix = internal
          ? (prior.empty() ? std::string{"static "} : std::format("static {} items[{}]; extern ", spelling, prior))
          : std::format("extern {0} items[{1}]; {0} items[]; ", spelling, prior);
      const auto text = prefix + std::format(
          "{0} items[{1}] = {{-1, +2, -0xfffffffdU,}}, next = 9; extern {0} items[];", spelling, written);
      const auto definition = text.rfind("items", text.find('='));
      const auto input = pp::preprocess(session, text, file);
      const auto unit = analyze(input.region);
      check(input.diags.empty() && unit && unit->objects.size() == 2, text);
      if (!unit || unit->objects.size() != 2) continue;
      const auto& items = unit->objects.front();
      const auto& next = unit->objects.back();
      const auto tentative = !internal ? text.find("items", text.find(';')) :
          prior.empty() ? std::string::npos : text.find("items");
      check(items.linkage == (internal ? ast::Linkage::internal : ast::Linkage::external) &&
            items.type == type && items.first_bound &&
            input.region.site(*items.first_bound).offset == (prior.empty() ? definition : text.find("items")) &&
            (items.first_tentative ? input.region.site(*items.first_tentative).offset : std::string::npos) == tentative &&
            items.initializer && input.region.site(items.initializer->definition_token).offset == definition &&
            next.type == element && next.initializer &&
            next.initializer->value == ast::int_value(in, target, element, 9), text);
      if (!items.initializer) continue;
      const auto init = items.initializer->value;
      const bool aggregate = init != ast::ConstId::none && in.values.is<ast::VAggregate>(init);
      check(aggregate, text);
      if (!aggregate) continue;
      const auto value = in.values.get<ast::VAggregate>(init);
      const auto elems = in.seqs.elements(value.elems);
      constexpr std::array expected{-1, 2, 3, 0, 0};
      check(value.type == type && elems.size() == count, text);
      if (elems.size() != count) continue;
      for (std::size_t i = 0; i < elems.size(); ++i)
        check(elems[i] == ast::int_value(in, target, element, expected[i]), text);
    }
  }

  // N3096 §§6.6, 6.7.10 and N3220 §§6.6, 6.7.11. Each clause
  // evaluates in its own type before conversion to the element type.
  const auto verify = [&](std::string_view text, B kind, std::initializer_list<int> expected,
                          bool frozen = false, ast::Linkage linkage = ast::Linkage::internal) {
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && !unit->objects.empty() && unit->objects.back().initializer, text);
    if (!unit || unit->objects.empty() || !unit->objects.back().initializer) return;
    const auto& object = unit->objects.back();
    const auto init = object.initializer->value;
    const bool aggregate = init != ast::ConstId::none && in.values.is<ast::VAggregate>(init);
    check(aggregate, text);
    if (!aggregate) return;
    const auto value = in.values.get<ast::VAggregate>(init);
    const auto elems = in.seqs.elements(value.elems);
    const auto element = ast::builtin(in, kind, frozen ? ast::Cv::const_ : ast::Cv::none);
    const auto bound = ast::int_value(in, target, target.size_type, expected.size());
    const auto type = ast::array_of(in, target, element, bound);
    check(in.canonical(object.type) == type && in.canonical(value.type) == type &&
          elems.size() == expected.size() && (!frozen || object.linkage == linkage), text);
    if (elems.size() != expected.size()) return;
    std::size_t index = 0;
    for (const auto number : expected)
      check(elems[index++] == ast::int_value(in, target, kind, number), text);
  };
  verify("static int items[] = {[1] = 7};", B::int_, {0, 7});
  verify("unsigned int items[] = {[1] = 7};", B::unsigned_int, {0, 7});
  verify("unsigned int items[2] = {[1] = 7};", B::unsigned_int, {0, 7});
  verify("static const int a[] = {[2] = 4};", B::int_, {0, 0, 4}, true);
  verify("const int a[] = {[2] = 4}; extern const int a[3];", B::int_, {0, 0, 4}, true, ast::Linkage::external);
  verify("extern const unsigned short a[3]; const unsigned short a[] = {65537, sizeof a};",
         B::unsigned_short, {1, 6, 0}, true, ast::Linkage::external);
  verify("const char route[] = {'A', 'B', 0};", B::char_, {65, 66, 0}, true, ast::Linkage::external);
  verify("typedef int Row[2]; const Row a = {1, 2};", B::int_, {1, 2}, true, ast::Linkage::external);
  verify("static const unsigned short a[1] = {[0] = 65537};", B::unsigned_short, {1}, true);
  verify("extern int a[4]; int a[] = {[sizeof a / sizeof a[0] - 2] = 5};", B::int_, {0, 0, 5, 0});
  verify("int a[] = {2 * 3, 1 + 2};", B::int_, {6, 3});
  verify("int a[1] = {1 + 2};", B::int_, {3});
  verify("static const unsigned short a[] = {1};", B::unsigned_short, {1}, true);
  verify("static const int a[2] = {3, 4};", B::int_, {3, 4}, true);
  verify("static const bool a[] = {-2, 0, 1 + 1};", B::bool_, {1, 0, 1}, true);
  verify("typedef long long Wide; static const Wide a[3]; extern const Wide a[] = {sizeof a, -1};",
         B::long_long, {24, -1, 0}, true);
  verify("static const unsigned char a[] = {258, -1}; extern const unsigned char a[2];",
         B::unsigned_char, {2, 255}, true);
  verify(R"(static const char a[] = "a\0" "b";)", B::char_, {97, 0, 98, 0}, true);
  verify(R"(static const unsigned char a[2] = {"\377x",};)", B::unsigned_char, {255, 120}, true);
  verify(R"(static const signed char a[4]; extern const signed char a[] = "ab";)",
         B::signed_char, {97, 98, 0, 0}, true);
  verify("static const unsigned short a[4] = {1 + 2, (1U << 16) + 7, 'A' + 1,};",
         B::unsigned_short, {3, 7, 66, 0}, true);
  verify("typedef unsigned char Byte; static Byte a[] = {'A', (Byte)258 + 255, 512 / 2};",
         B::unsigned_char, {65, 1, 0});
  verify("bool flags[] = {1ULL << 40, 4 - 4, 0 && 1 / 0, 1 || 1 / 0};", B::bool_, {1, 0, 0, 1});
  verify("int first[2], a[4] = {sizeof first, sizeof a, sizeof first[0], sizeof a[0]};",
         B::int_, {8, 16, 4, 4});
  verify("extern int a[3]; int a[] = {sizeof a, 0 ? 1, 2 : 7};", B::int_, {12, 7, 0});
  verify("int a[] = {_Generic(1U, unsigned: 9, default: 9 / 0), 1 ? 3 : (4, 5)};", B::int_, {9, 3});

  for (const auto& [text, marker] : std::array{
           std::pair{"int n; int a[] = {[1] = n, [1] = 7};", "n,"},
           std::pair{"int n; int a[] = {2, n};", "n}"},
           std::pair{"int a[] = {sizeof later}; int later;", "later}"},
           std::pair{"int a[] = {sizeof a};", "a}"},
           std::pair{"int a[] = {3, (1, 2)};", ", 2"},
           std::pair{"static const unsigned short a[2] = {1, 7 / 0};", "7 /"}}) {
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && !unit && unit.error().at.item == ast::ItemId{1} &&
          input.region.site(unit.error().at.offset).offset == std::string_view(text).find(marker), text);
  }

  constexpr std::string_view tables =
      "static const signed char rows[3]; static const unsigned short a[1] = {}; "
      "static const int data[3]; static const int data[] = {};";
  const auto declarations = pp::preprocess(session, tables, file);
  const auto zeroes = analyze(declarations.region);
  check(declarations.diags.empty() && zeroes && zeroes->objects.size() == 3, tables);
  if (zeroes && zeroes->objects.size() == 3) {
    constexpr std::array kinds{B::signed_char, B::unsigned_short, B::int_};
    constexpr std::array counts{3, 1, 3};
    for (unsigned i = 0; i < kinds.size(); ++i) {
      const auto& object = zeroes->objects[i];
      const auto element = ast::builtin(in, kinds[i], ast::Cv::const_);
      const auto size = ast::int_value(in, target, target.size_type, counts[i]);
      check(object.linkage == ast::Linkage::internal && object.type == ast::array_of(in, target, element, size) &&
            object.first_bound == object.first_token && object.first_tentative.has_value() == (i != 1) &&
            object.initializer.has_value() == (i != 0) &&
            (!object.initializer || object.initializer->value == ast::ConstId::none), tables);
    }
  }

  // The shared budget includes target bytes once per object plus two
  // ConstId copies per initialized element. Keep the dense list tiny.
  const auto reject = [&](std::string_view text, std::string_view token, Problem problem) {
    const auto source = pp::preprocess(session, text, file);
    const auto unit = analyze(source.region);
    const auto* reason = unit ? nullptr : std::get_if<Problem>(&unit.error().failure);
    check(source.diags.empty() && reason && *reason == problem &&
          source.region.site(unit.error().at.offset).offset == text.find(token), text);
  };
  for (const auto& [spelling, limit] : std::array{
           std::pair{"unsigned short", 134217723u}, std::pair{"unsigned char", 268435447u}}) {
    const auto near_limit = [&](unsigned count) {
      return std::format("static const {0} space[{1}]; typedef {0} Word; "
                         "static const Word a[1]; static const Word a[1] = {{-1U,}}; static const Word a[1];",
                         spelling, count);
    };
    const auto exact = near_limit(limit);
    const auto input = pp::preprocess(session, exact, file);
    const auto result = analyze(input.region);
    check(input.diags.empty() && result && result->objects.size() == 2, exact);
    if (result && result->objects.size() == 2) {
      const auto& object = result->objects.back();
      check(object.first_tentative == object.first_token && object.first_bound == object.first_token &&
            input.region.site(object.first_token).offset == exact.find("a[1]") && object.initializer &&
            input.region.site(object.initializer->definition_token).offset == exact.find("a[1] ="),
            "retain the tentative site and the separate initialized definition at the budget limit");
    }
    reject(near_limit(limit + 1), "{", Problem::dense_array_initializer_too_large);
  }
  // Reserve the image once and two copies of each constant ID. The
  // bound can be inferred, written here or inherited from a prior declaration.
  struct Dense { B kind; std::string_view declaration; };
  for (const auto& [kind, declaration] : std::array{
           Dense{B::unsigned_int, "extern unsigned int items[2]; unsigned int items[] = {1};"},
           Dense{B::unsigned_int, "extern unsigned int items[]; unsigned int items[] = {1,-2,};"},
           Dense{B::unsigned_int, "static unsigned int items[2]; extern unsigned int items[] = {1};"},
           Dense{B::unsigned_int, "static unsigned int items[] = {1,-2,}; extern unsigned int items[2];"},
           Dense{B::bool_, "bool items[2] = {2};"},
           Dense{B::int_, "const int items[] = {1,2}; extern const int items[2];"},
           Dense{B::unsigned_char, "extern const unsigned char items[2]; const unsigned char items[] = {1};"},
           Dense{B::long_long, "const long long items[2]; const long long items[] = {1};"},
           Dense{B::int_, "static const int items[] = {1,2}; extern const int items[2];"},
           Dense{B::int_, "static const int items[2] = {1};"},
           Dense{B::long_long, "static const long long items[2]; extern const long long items[] = {1};"},
           Dense{B::unsigned_short, "typedef unsigned short Word; static Word items[] = {1,2};"},
           Dense{B::long_long, "typedef long long Wide; static Wide items[2]; extern Wide items[] = {1};"}}) {
    const auto available = (ast::u64{1} << 28) - 2 * (target[kind].size + 2 * sizeof(ast::ConstId));
    const auto reserve = [&](ast::u64 count) {
      return std::format("static const unsigned char space[{}]; {}", count, declaration);
    };
    const auto exact = pp::preprocess(session, reserve(available), file);
    const auto fits = analyze(exact.region);
    check(exact.diags.empty() && fits && fits->objects.size() == 2, declaration);
    reject(reserve(available + 1), "{", Problem::dense_array_initializer_too_large);
  }
  constexpr std::string_view compact_const =
      "static const int a[67108864]; static const int a[] = {};";
  const auto full = pp::preprocess(session, compact_const, file);
  const auto image = analyze(full.region);
  check(full.diags.empty() && image && image->objects.size() == 1 && image->objects[0].initializer &&
        image->objects[0].initializer->value == ast::ConstId::none, compact_const);
  reject(std::string(compact_const) + " static const char b[1];", "1]", Problem::static_array_budget_exceeded);
  // A layout-only declaration needs no image, even when the storage
  // budget is exhausted. Each compact read-only definition pays once.
  const auto external = std::string(compact_const) + " extern int *const slots[1];";
  const auto declaration = pp::preprocess(session, external, file);
  check(declaration.diags.empty() && analyze(declaration.region), external);
  reject(external + " int *const slots[];", "slots", Problem::static_array_budget_exceeded);
  reject(external + " int *const slots[] = {};", "slots", Problem::static_array_budget_exceeded);
  constexpr std::string_view compact_external =
      "extern const int rows[67108864]; const int rows[]; const int rows[] = {}; extern const char unused[1];";
  const auto compact_input = pp::preprocess(session, compact_external, file);
  const auto compact_unit = analyze(compact_input.region);
  check(compact_input.diags.empty() && compact_unit && compact_unit->objects.size() == 2, compact_external);
  if (compact_unit && compact_unit->objects.size() == 2) {
    const auto& rows = compact_unit->objects[0];
    check(rows.linkage == ast::Linkage::external && rows.first_bound == rows.first_token && rows.first_tentative &&
          compact_input.region.site(*rows.first_tentative).offset == compact_external.find("rows[];") &&
          rows.initializer && rows.initializer->value == ast::ConstId::none &&
          compact_input.region.site(rows.initializer->definition_token).offset == compact_external.find("rows[] =") &&
          !compact_unit->objects[1].first_tentative && !compact_unit->objects[1].initializer, compact_external);
  }
  reject(std::string(compact_const) + " const int extra[];", "extra", Problem::static_array_budget_exceeded);
  const auto layout_only = std::string(compact_const) + " extern const int more[2];";
  reject(layout_only + " const int more[];", "more[2]", Problem::static_array_budget_exceeded);
  reject(layout_only + " const int more[] = {};", "more[2]", Problem::static_array_budget_exceeded);
  reject("const int items[] = {};", "{", Problem::empty_initializer_for_incomplete_array);
  reject("const int items[1] = {1, 2};", "2", Problem::excess_array_initializer_elements);
  // Each zero array alone exceeds the dense budget. Neither needs an element list.
  constexpr std::string_view compact =
      "static int a[67108865], b[67108865] = {}; extern int a[], b[];";
  const auto zeros = pp::preprocess(session, compact, file);
  const auto sparse = analyze(zeros.region);
  check(zeros.diags.empty() && sparse && sparse->objects.size() == 2 &&
        sparse->objects[0].first_tentative && !sparse->objects[0].initializer &&
        sparse->objects[1].initializer && sparse->objects[1].initializer->value == ast::ConstId::none, compact);
  reject(R"(short rows[] = "x";)", "=", Problem::unsupported_declarator);
  reject(R"(typedef unsigned short Word; static Word rows[2] = "x";)", "=", Problem::unsupported_declarator);
  reject("typedef long Wide; extern Wide rows[1]; long rows[] = {1, -2};", "-2",
         Problem::excess_array_initializer_elements);
  reject("static bool rows[];", "[", Problem::incomplete_internal_tentative_array);
  reject("static int items[67108864] = {1};", "{", Problem::dense_array_initializer_too_large);
  reject("static int items[1]; extern int items[] = {2, -3};", "-3", Problem::excess_array_initializer_elements);
  reject("static unsigned int items[] = {};", "{", Problem::empty_initializer_for_incomplete_array);
  reject("int items[67108864] = {1};", "{", Problem::dense_array_initializer_too_large);
  reject("extern int items[1]; int items[] = {2, -3};", "-3", Problem::excess_array_initializer_elements);
  reject("unsigned int items[2] = {1, -};", "}", Problem::expected_array_initializer_element);
  reject("int items[2] = {1 7};", "7", Problem::expected_array_initializer_separator);
  reject("int items[1] = {1} int tail;", "int tail", Problem::expected_array_initializer_end);
  reject("extern unsigned int items[]; unsigned int items[] = {};", "{", Problem::empty_initializer_for_incomplete_array);
  reject("int items[] = {1, -};", "}", Problem::expected_array_initializer_element);
  reject("static const int a[];", "[", Problem::incomplete_internal_tentative_array);
  reject("static const int a[1]; static const int a[] = {1, 2};", "2", Problem::excess_array_initializer_elements);
  reject("static const unsigned short a[] = {};", "{", Problem::empty_initializer_for_incomplete_array);
  reject("static const unsigned short a[1] = {,1};", ",", Problem::expected_array_initializer_element);
  reject("static const unsigned short a[1] = {1} int b;", "int b", Problem::expected_array_initializer_end);
  constexpr auto deferred = Problem::unsupported_static_const_array_initializer;
  reject("int items[1] = {2 * 3, 4 + 5};", "4 +", Problem::excess_array_initializer_elements);
  verify("int items[1] = {{1 + 2}};", B::int_, {3});
  verify("static const unsigned short a[1] = {{1}};", B::unsigned_short, {1}, true);
  reject("static const unsigned short a[1] = {1+2, (4)};", "(4", Problem::excess_array_initializer_elements);
  reject("static const unsigned short a[1] = {1.0};", "1.0", deferred);
}

// N3096 §§6.2.2, 6.2.7, 6.7.10 and 6.9.2. A later extern
// inherits internal linkage and the complete type, including every row.
void fixed_file_matrices() {
  using B = ast::Builtin;
  constexpr auto file = "/c23-unit/file-matrices.c";
  constexpr ast::ItemId item{1};
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
  };
  const auto verify = [&](std::string_view text, ast::Linkage linkage) {
    const auto input = pp::preprocess(text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->objects.size() == 5, text);
    if (!unit || unit->objects.size() != 5) return;
    const auto array = [&](ast::QualType element, unsigned count) {
      return ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, count));
    };
    const auto aggregate = [&](ast::QualType type, std::initializer_list<ast::ConstId> elements) {
      return in.intern_value(ast::VAggregate{type, in.intern_seq(std::span<const ast::ConstId>(elements))});
    };
    const auto row = array(ast::builtin(in, B::unsigned_short, ast::Cv::const_), 3);
    const auto matrix = array(row, 2);
    const auto word = [&](unsigned n) { return ast::int_value(in, target, B::unsigned_short, n); };
    const auto initial = aggregate(row, {word(1), word(21), word(0)});
    const auto omitted = aggregate(row, {word(0), word(0), word(0)});
    const auto& objects = unit->objects;
    const auto& rows = objects[0];
    check(rows.linkage == linkage && rows.type == matrix && rows.first_bound == rows.first_token &&
          rows.first_tentative == rows.first_token && input.region.site(rows.first_token).offset == text.find("rows") &&
          rows.initializer && input.region.site(rows.initializer->definition_token).offset == text.find("rows[2][1") &&
          rows.initializer->value == aggregate(matrix, {initial, omitted}), text);
    const auto base = in.intern_value(ast::VEntity{rows.entity});
    constexpr std::array<ast::u32, 1> index{1};
    const auto path = in.intern_seq(std::span<const ast::u32>(index));
    check(objects[1].initializer && objects[1].initializer->value == in.intern_value(ast::VLvalue{base, path, 6}),
          "addressing the second row advances by three unsigned shorts");

    const auto pair = array(ast::builtin(in, B::int_), 2);
    const auto plane = array(pair, 3);
    const auto& bare = objects[2];
    const auto& blank = objects[3];
    check(bare.type == plane && blank.type == plane && bare.entity != blank.entity &&
          bare.linkage == linkage && blank.linkage == linkage &&
          bare.first_tentative == bare.first_token && !bare.initializer && !blank.first_tentative &&
          blank.initializer && blank.initializer->value == ast::ConstId::none, text);
    const auto integer = [&](unsigned n) { return ast::int_value(in, target, B::int_, n); };
    const auto zero = aggregate(pair, {integer(0), integer(0)});
    const auto first = aggregate(plane, {aggregate(pair, {integer(1), integer(0)}),
                                         aggregate(pair, {integer(2), integer(3)}), zero});
    const auto empty = aggregate(plane, {zero, zero, zero});
    const auto cube = array(plane, 2);
    check(objects[4].linkage == linkage && objects[4].type == cube && objects[4].initializer &&
          objects[4].initializer->value == aggregate(cube, {first, empty}), text);
  };
  verify("static const unsigned short rows[1 + 1][3]; extern const unsigned short rows[2][3]; "
         "static const unsigned short rows[2][1 + 2] = {{65537, 3 * 7},}; "
         "static const void *second = &rows[1]; "
         "static int bare[3][2], blank[3][2] = {}; extern int bare[3][2], blank[3][2]; "
         "static int cube[2][3][2] = {{{{1,}, {}}, {{2}, 3}}, {}};", ast::Linkage::internal);
  verify("const unsigned short rows[1 + 1][3]; extern const unsigned short rows[2][3]; "
         "const unsigned short rows[2][1 + 2] = {{65537, 3 * 7},}; "
         "const void *second = &rows[1]; "
         "int bare[3][2], blank[3][2] = {}; extern int bare[3][2], blank[3][2]; "
         "int cube[2][3][2] = {{{{1,}, {}}, {{2}, 3}}, {}};", ast::Linkage::external);

  // N3096 §§6.3.2.1, 6.6 and 6.7.6.1–2. The suffix belongs
  // to the pointee, so the object itself has no array bound.
  constexpr std::string_view pointers =
      "typedef int Row[2]; int a[2][2]; extern int (*p)[1+1]; int (*p)[2] = a; "
      "static int (*const second)[2] = &a[1]; extern int (*const second)[2]; "
      "const int (*view)[2] = a; int (*whole)[2][2] = &a; "
      "int ((*ptr))[2]; extern Row *ptr; Row *alias = a; "
      "extern int (*imported)[2]; int read(void) { return p[1][0]; }";
  const auto tokens = pp::preprocess(pointers, file);
  const auto declarations = analyze(tokens.region);
  check(tokens.diags.empty() && declarations && declarations->objects.size() == 8 &&
        declarations->functions.size() == 1 && declarations->functions.front().definition, pointers);
  if (declarations && declarations->objects.size() == 8) {
    const auto& objects = declarations->objects;
    const auto two = ast::int_value(in, target, target.size_type, 2);
    const auto row = ast::array_of(in, target, ast::builtin(in, B::int_), two);
    const auto pointer = ast::pointer_to(in, row);
    const auto view = ast::pointer_to(in, ast::array_of(in, target, ast::builtin(in, B::int_, ast::Cv::const_), two));
    const auto matrix = ast::array_of(in, target, row, two);
    const auto base = in.intern_value(ast::VEntity{objects[0].entity});
    const auto direct = in.intern_value(ast::VLvalue{base, in.intern_seq(std::span<const ast::u32>{}), 0});
    constexpr std::array<ast::u32, 1> index{1};
    const auto second = in.intern_value(ast::VLvalue{base, in.intern_seq(std::span<const ast::u32>(index)), 8});
    check(objects[0].type == matrix && tokens.region.site(objects[1].first_token).offset == pointers.find("p)[1") &&
          objects[1].initializer &&
          tokens.region.site(objects[1].initializer->definition_token).offset == pointers.find("p)[2] ="), pointers);
    const std::array types{pointer, ast::with_cv(pointer, ast::Cv::const_), view, ast::pointer_to(in, matrix),
                           pointer, pointer, pointer};
    for (unsigned i = 1; i < objects.size(); ++i) {
      const auto& object = objects[i];
      check(in.canonical(object.type) == types[i - 1] && !object.first_bound &&
            object.linkage == (i == 2 ? ast::Linkage::internal : ast::Linkage::external) &&
            object.first_tentative.has_value() == (i == 5) && object.initializer.has_value() == (i != 5 && i != 7) &&
            (!object.initializer || object.initializer->value == (i == 2 ? second : direct)), pointers);
    }
  }

  // N3096 §§6.7.6.2 and 6.7.8. The alias names the entire matrix.
  // Qualifying it reaches the integer elements through both dimensions.
  constexpr std::string_view grids =
      "typedef int Grid[2][2]; typedef int Grid[1+1][2]; "
      "Grid a = {{1},{2}}; extern int a[2][2]; static const Grid fixed = {{1},{2}}; "
      "int f(void) { typedef int A[2][3]; A scratch; typedef int B, Local[2][2]; "
      "static const Local saved = {{1},{2}}; Grid temp = {{1},{2}}; return temp[1][0]; }";
  const auto grid_source = pp::preprocess(grids, file);
  const auto grid_unit = analyze(grid_source.region);
  check(grid_source.diags.empty() && grid_unit && grid_unit->standalone_aliases.size() == 1 &&
        grid_unit->objects.size() == 2 && grid_unit->functions.size() == 1 && grid_unit->functions[0].definition, grids);
  if (grid_unit && grid_unit->standalone_aliases.size() == 1 && grid_unit->objects.size() == 2 &&
      grid_unit->functions.size() == 1 && grid_unit->functions[0].definition) {
    const auto two = ast::int_value(in, target, target.size_type, 2);
    const auto row = ast::array_of(in, target, ast::builtin(in, B::int_), two);
    const auto grid = ast::array_of(in, target, row, two);
    const auto frozen = in.qualified(grid, ast::Cv::const_);
    const auto& a = grid_unit->objects[0];
    const auto& fixed = grid_unit->objects[1];
    check(in.canonical(grid_unit->standalone_aliases[0].type) == grid && a.type == grid && a.first_bound == a.first_token &&
          a.initializer && a.linkage == ast::Linkage::external && fixed.type == frozen && fixed.initializer &&
          fixed.linkage == ast::Linkage::internal, grids);
    const auto& fn = *grid_unit->functions[0].definition;
    const auto locals = in.seqs.elements(fn.body.locals);
    check(locals.size() == 3 && fn.static_locals.size() == 1, grids);
    if (locals.size() == 3 && fixed.initializer) {
      const auto saved = in.ast.get<ast::StaticVar>(locals[1].decl);
      check(locals[1].type == frozen && saved.value == fixed.initializer->value &&
            in.values.get<ast::VAggregate>(saved.value).type == frozen, grids);
      const auto temp = in.ast.get<ast::LocalVar>(locals[2].decl);
      const auto list = in.ast.get<ast::InitList>(temp.init.id);
      const auto rows = in.ast.children(list.elems);
      check(locals[2].type == grid && list.info.type == grid && rows.size() == 2, grids);
      for (const auto child : rows) {
        const auto cells = in.ast.get<ast::InitList>(child.id);
        const auto pair = in.ast.children(cells.elems);
        check(cells.info.type == row && pair.size() == 2 && in.ast.is<ast::ValueInit>(pair[1].id), grids);
      }
    }
  }

  constexpr std::string_view composite =
      "extern int a[][3]; int a[][3] = {{1}, {2}}; extern int b[2][3]; int b[][3] = {{1}, {2}}; "
      "extern int c[2][3]; int c[][3] = {}; extern int d[][3];";
  const auto prior = pp::preprocess(composite, file);
  const auto completed = analyze(prior.region);
  check(prior.diags.empty() && completed && completed->objects.size() == 4, composite);
  if (completed && completed->objects.size() == 4) {
    const auto& objects = completed->objects;
    check(objects[0].first_bound && objects[0].initializer && objects[1].initializer &&
          objects[0].first_bound == objects[0].initializer->definition_token &&
          objects[1].first_bound == objects[1].first_token && objects[0].type == objects[1].type &&
          objects[0].initializer->value == objects[1].initializer->value && objects[2].type == objects[1].type &&
          objects[2].initializer && objects[2].initializer->value == ast::ConstId::none &&
          !objects[3].first_bound && !objects[3].first_tentative && !objects[3].initializer, composite);
  }

  constexpr std::string_view inherited = "extern int a[4][2]; int a[][2]={{1}};";
  const auto known = pp::preprocess(inherited, file);
  const auto retained = analyze(known.region);
  check(known.diags.empty() && retained && retained->objects.size() == 1, inherited);
  if (retained && retained->objects.size() == 1) {
    const auto& object = retained->objects.front();
    const auto row = ast::array_of(in, target, ast::builtin(in, B::int_), ast::int_value(in, target, target.size_type, 2));
    const auto four = ast::int_value(in, target, target.size_type, 4);
    check(object.first_bound == object.first_token && object.type == ast::array_of(in, target, row, four) &&
          object.initializer && in.seqs.elements(in.values.get<ast::VAggregate>(object.initializer->value).elems).size() == 4,
          inherited);
  }

  constexpr std::string_view tentative = "int m[2][3]; extern int m[2][3]; extern int imported[2][3];";
  const auto source = pp::preprocess(tentative, file);
  const auto parsed = analyze(source.region);
  check(source.diags.empty() && parsed && parsed->objects.size() == 2 &&
        parsed->objects[0].type == parsed->objects[1].type &&
        parsed->objects[0].first_tentative == parsed->objects[0].first_token &&
        !parsed->objects[0].initializer && !parsed->objects[1].first_tentative && !parsed->objects[1].initializer,
        tentative);

  using enum c23::TranslationUnitProblem;
  const auto reject = [&](std::string_view code, std::string_view marker, c23::TranslationUnitProblem expected,
                          bool conflict = false) {
    const auto bad = pp::preprocess(code, file);
    const auto result = analyze(bad.region);
    const auto* reason = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
    check(bad.diags.empty() && reason && *reason == expected && result.error().at.item == item &&
          bad.region.site(result.error().at.offset).offset == code.find(marker) &&
          result.error().previous.has_value() == conflict &&
          (!conflict || bad.region.site(result.error().previous->offset).offset == code.find("rows")), code);
  };
  reject("extern int (*rows)[2]; int (*rows)[3];", "rows)[3]", incompatible_object_type, true);
  reject("int (*rows)[2]; extern const int (*rows)[1+1];", "rows)[1+", incompatible_object_type, true);
  reject("int *rows[2]; int (*rows)[2];", "rows)[2]", incompatible_object_type, true);
  reject("int a[2][3]; int (*p)[2] = a;", "a;", unsupported_object_initializer);
  reject("const int a[2][2]; int (*p)[2] = a;", "a;", unsupported_object_initializer);
  reject("int (*p)[];", "[]", unsupported_object_array_bound);
  reject("extern int (*p)[2][0];", "0", invalid_object_array_bound);
  reject("int (*p)[2 - 2];", "2 -", invalid_object_array_bound);
  reject("int (*p)[missing];", "missing", unsupported_object_array_bound);
  reject("typedef int Grid[2][2]; Grid rows; extern int rows[2][3];", "rows[2]", incompatible_object_type, true);
  reject("typedef int rows[2][2]; typedef int rows[2][3];", "rows[2][3]", conflicting_typedef_type, true);
  reject("typedef int Grid[2][2]; Grid extra[0];", "0]", invalid_object_array_bound);
  reject("typedef int Row[2]; Row rows[3]; extern int rows[2][3];", "rows[2]", incompatible_object_type, true);
  reject("typedef int Row[2]; extern int rows[3][2]; const Row rows[3];", "rows[3];", incompatible_object_type, true);
  reject("typedef int Row[2]; typedef Row rows[3]; typedef int rows[3][3];",
         "rows[3][3]", conflicting_typedef_type, true);
  reject("typedef int Row[2]; Row a[] = {};", "{", empty_initializer_for_incomplete_array);
  reject("typedef int Grid[2147483648ULL][2147483649ULL];", "2147483649ULL", array_typedef_bound_too_large);
  reject("static int rows[2][3]; extern int rows[3][2];", "rows[3]", incompatible_object_type, true);
  reject("static int rows[2][3]; static int rows[2][4];", "rows[2][4]", incompatible_object_type, true);
  reject("static int m[2][1 - 1];", "1 -", invalid_object_array_bound);
  reject("static int m[2][];", "[]", unsupported_object_array_bound);
  reject("extern int rows[2][3]; int rows[3][2];", "rows[3]", incompatible_object_type, true);
  reject("extern const int rows[2][3]; const int rows[2][4] = {};", "rows[2][4]", incompatible_object_type, true);
  reject("int rows[2][3]; extern const int rows[2][1+2];", "rows[2][1", incompatible_object_type, true);
  reject("extern int rows[6]; int rows[2][3];", "rows[2]", incompatible_object_type, true);
  reject("extern int m[2][0];", "0", invalid_object_array_bound);
  reject("extern int rows[][3]; int rows[][2] = {{1}};", "rows[][2]", incompatible_object_type, true);
  reject("static int a[][2];", "[][2]", incomplete_internal_tentative_array);
  reject("int a[][2] = {};", "{", empty_initializer_for_incomplete_array);
  reject("int a[][0] = {{1}};", "0]", invalid_object_array_bound);
  reject("extern int a[1][2]; int a[][2] = {{1}, {7}};", "{7}", excess_array_initializer_elements);
  reject("int m[2][];", "[]", unsupported_object_array_bound);
  reject("const int m[2][1] = {{1, 3}};", "3}", excess_array_initializer_elements);
  reject("static int m[2][2] = {1, 2, 3, 4, 5};", "5}", excess_array_initializer_elements);
  reject("int m[2][2] = {1, 2, {3, 4, 5}};", "5}", excess_array_initializer_elements);
  reject("static int m[2][1] = {{1, 3}};", "3}", excess_array_initializer_elements);
  reject("static int m[1][2] = {{1}, {3}};", "{3}", excess_array_initializer_elements);
  std::string rank = "static int m";
  for (unsigned i = 0; i < 32; ++i) rank += "[1]";
  const auto limit = pp::preprocess(rank + ";", file);
  check(limit.diags.empty() && analyze(limit.region), rank);
  reject(rank + "[2];", "[2]", unsupported_declarator);
  const auto alias_rank = "typedef int Grid" + rank.substr(rank.find('['));
  const auto list_alias = pp::preprocess("typedef int A[2][3]; typedef int B, A[2][3];", file);
  const auto repeated = analyze(list_alias.region);
  check(list_alias.diags.empty() && repeated && repeated->standalone_aliases.size() == 1 && repeated->objects.empty(),
        "the equivalent matrix in a typedef list retains its original binding");
  const auto max_alias = pp::preprocess(alias_rank + ";", file);
  check(max_alias.diags.empty() && analyze(max_alias.region), alias_rank);
  reject(alias_rank + "[2];", "[2]", unsupported_typedef_declarator);
  const auto composed_rank = alias_rank.substr(0, alias_rank.size() - 3) +
      "; typedef Grid Full[1]; Grid rows[1]; extern Full rows; void f(void) { Grid local[1]; }";
  const auto full_rank = pp::preprocess(composed_rank, file);
  check(full_rank.diags.empty() && analyze(full_rank.region), composed_rank);
  reject(alias_rank + "; Grid a[2];", "[2]", unsupported_declarator);
  reject(alias_rank + "; typedef Grid Extra[2];", "[2]", unsupported_typedef_declarator);

  // Prepay the read-only image once. The initializer adds two copies
  // of each row handle and each scalar handle, with no second image.
  const auto reserve = [](ast::u64 n) {
    return std::format("static const unsigned char space[{}]; static const unsigned short a[2][3]; "
                       "extern const unsigned short a[2][3]; static const unsigned short a[2][3] = {{{{1}}}};", n);
  };
  constexpr auto budget = ast::u64{1} << 28;
  const auto bytes = 6 * target[B::unsigned_short].size;
  const auto available = budget - bytes - 2 * sizeof(ast::ConstId) * (2 + 6);
  const auto exact = pp::preprocess(reserve(available), file);
  check(exact.diags.empty() && analyze(exact.region), "the prepaid matrix and its dense image fit exactly");
  reject(reserve(available + 1), "{", dense_array_initializer_too_large);
  constexpr std::string_view compact =
      "static const int m[8192][8192]; static const int m[8192][8192] = {}; extern const int m[8192][8192];";
  const auto descriptor = pp::preprocess(std::string(compact) + " const int (*large)[8192][8192] = &m;", file);
  check(descriptor.diags.empty() && analyze(descriptor.region), "the row pointer reserves no second matrix image");
  const auto full = pp::preprocess(compact, file);
  const auto result = analyze(full.region);
  check(full.diags.empty() && result && result->objects.size() == 1 && result->objects.front().initializer &&
        result->objects.front().initializer->value == ast::ConstId::none, compact);
  reject(reserve(budget - bytes + 1), "2][3]", static_array_budget_exceeded);
  const auto alias_storage = [](ast::u64 n) {
    return std::format("typedef unsigned short Grid[2][3]; static const unsigned char space[{}]; "
                       "const Grid table = {{}}; extern const unsigned short table[2][3];", n);
  };
  const auto alias_fit = pp::preprocess(alias_storage(budget - bytes), file);
  check(alias_fit.diags.empty() && analyze(alias_fit.region), "the alias reserves no image before the definition");
  reject(alias_storage(budget - bytes + 1), "table", static_array_budget_exceeded);

  // A declaration alone needs no image. The later compact definition
  // pays for all six elements, without any dense aggregate handles.
  const auto external = [](ast::u64 n, std::string_view init = "{}") {
    return std::format("static const unsigned char space[{}]; extern const unsigned short a[2][3]; "
                       "const unsigned short a[2][3] = {};", n, init);
  };
  const auto fits = pp::preprocess(external(budget - bytes), file);
  const auto paid = analyze(fits.region);
  check(fits.diags.empty() && paid && paid->objects.size() == 2 && paid->objects[1].initializer &&
        paid->objects[1].initializer->value == ast::ConstId::none && !paid->objects[1].first_tentative,
        "the first external definition charges exactly twelve bytes");
  reject(external(budget - bytes + 1), "a[2][3];", static_array_budget_exceeded);
  const auto dense = pp::preprocess(external(available, "{{1}}"), file);
  check(dense.diags.empty() && analyze(dense.region), "external dense rows share the internal image budget");
  reject(external(available + 1, "{{1}}"), "{", dense_array_initializer_too_large);
}

// N3096 §§6.6, 6.7.10/17–22. File and block static arrays share
// a typed image. Backward designators reset the cursor but preserve extent.
void static_array_designators() {
  using B = ast::Builtin;
  using File = c23::TranslationUnitProblem;
  using Block = c23::IntReturnBodyProblem;
  const auto& target = ast::x86_64_linux;
  constexpr auto file = "/c23-unit/static-designators.c";
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  const auto compare = [&](std::string_view declaration, B kind, std::initializer_list<int> expected) {
    const auto text = std::format("{0} void f(void) {{ {0} }}", declaration);
    const auto input = pp::preprocess(text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->objects.size() == 1 && unit->functions.size() == 1 &&
          unit->functions.front().definition, text);
    if (!unit || unit->objects.size() != 1 || unit->functions.size() != 1 || !unit->functions.front().definition) return;
    const auto& object = unit->objects.front();
    const auto& fn = *unit->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto cv = declaration.starts_with("static const") ? ast::Cv::const_ : ast::Cv::none;
    const auto count = ast::int_value(in, target, target.size_type, expected.size());
    const auto type = ast::array_of(in, target, ast::builtin(in, kind, cv), count);
    check(object.type == type && object.first_bound == object.first_token && object.initializer &&
          slots.size() == 1 && slots[0].type == type && slots[0].entity != object.entity &&
          in.ast.is<ast::StaticVar>(slots[0].decl), text);
    if (!object.initializer || slots.size() != 1 || !in.ast.is<ast::StaticVar>(slots[0].decl)) return;
    const auto local = in.ast.get<ast::StaticVar>(slots[0].decl);
    check(local.init.id == ast::NodeId::none && local.value == object.initializer->value &&
          in.values.is<ast::VAggregate>(local.value), text);
    if (!in.values.is<ast::VAggregate>(local.value)) return;
    const auto value = in.values.get<ast::VAggregate>(local.value);
    const auto cells = in.seqs.elements(value.elems);
    check(value.type == type && cells.size() == expected.size(), text);
    if (cells.size() != expected.size()) return;
    unsigned index = 0;
    for (int number : expected)
      check(cells[index++] == ast::int_value(in, target, kind, number), text);
  };
  // Braces delimit one scalar, even when empty. Only the enclosing
  // list advances the array position and determines the inferred extent.
  compare("static int a[] = {{}};", B::int_, {0});
  compare("static const unsigned char a[] = {[2]={258,}, [0]={7}, {}, [2]={-1}, {4+5,},};",
          B::unsigned_char, {7, 0, 255, 9});
  compare("static int a[] = {1};", B::int_, {1});
  compare("static char a[] = {1};", B::char_, {1});
  compare("static int a[2] = {[1]=7};", B::int_, {0, 7});
  compare("static const unsigned char a[] = {[sizeof(int)]=258, -1, [0]=9, [0]=257, 3,};",
          B::unsigned_char, {1, 3, 0, 0, 2, 255});
  compare("static bool a[5] = {1, [1 ? 2 : 9/0]=3, 4, [0]=0};", B::bool_, {0, 0, 1, 1, 0});

  const auto reject = [&](std::string_view decl, std::string_view marker, File global, Block local,
                          std::string_view prefix = {}) {
    for (const bool block : {false, true}) {
      const auto text = block ? std::format("{} void f(void) {{ {} }}", prefix, decl) : std::format("{} {}", prefix, decl);
      const auto input = pp::preprocess(text, file);
      const auto unit = analyze(input.region);
      const auto* body = unit ? nullptr : std::get_if<c23::IntReturnBodyError>(&unit.error().failure);
      const auto* problem = unit ? nullptr : std::get_if<File>(&unit.error().failure);
      check(input.diags.empty() && (block ? body && has_return_problem(*body, local) : problem && *problem == global) &&
            input.region.site(unit.error().at.offset).offset == text.find(marker), text);
    }
  };
  reject(R"(static char a[2][2] = {"ok", "abc"};)", R"("abc")", File::string_array_too_short,
         Block::unsupported_local_initializer);
  reject(R"(static signed char a[1][2] = {[0]={"a" "bc"}, [0]="x"};)", R"("a")", File::string_array_too_short,
         Block::unsupported_local_initializer);
  reject(R"(static char a[1][4] = {{"ab", 7}};)", "7", File::unsupported_string_array_initializer,
         Block::unsupported_local_initializer);
  reject("static int a[] = {[2]={1, 42}, [2]={3}};", "42", File::unsupported_static_const_array_initializer,
         Block::unsupported_local_initializer);
  reject("static int a[2][2] = {[0] = [1] = 7};", "[1]", File::unsupported_static_const_array_initializer,
         Block::unsupported_local_initializer);
  reject("static int a[2][2] = {[0]=, [1]={2}};", ",", File::expected_array_initializer_element,
         Block::unsupported_local_initializer);
  reject("static int a[2][2] = {[0][-1]=7};", "-1", File::negative_array_designator,
         Block::negative_array_designator);
  reject("static int a[2][2] = {[0][3]=7};", "3]", File::array_designator_out_of_bounds,
         Block::array_designator_out_of_bounds);
  reject("static int a[2][2] = {[0][1][0]=7};", "[0]=7", File::expected_array_designator_equal,
         Block::expected_array_designator_equal);
  reject("static int a[2][2] = {[0][1] 7};", "7", File::expected_array_designator_equal,
         Block::expected_array_designator_equal);
  reject("static int a[2][2] = {[1][1]=7, 8};", "8", File::excess_array_initializer_elements,
         Block::excess_static_array_initializer_elements);
  reject("static int a[2][2] = {[-1] = {3}};", "-1", File::negative_array_designator,
         Block::negative_array_designator);
  reject("static int a[2][2] = {[1] = {[3] = 9}};", "3]", File::array_designator_out_of_bounds,
         Block::array_designator_out_of_bounds);
  reject("static int a[2][2] = {[0] = {1, 2, 42}, [0] = {3}};", "42", File::excess_array_initializer_elements,
         Block::excess_static_array_initializer_elements);
  reject("static int a[2][2] = {1, [3] = {2}};", "3]", File::array_designator_out_of_bounds,
         Block::array_designator_out_of_bounds);
  reject("static int a[2][2] = {{{1, 42}}};", "42", File::unsupported_static_const_array_initializer,
         Block::unsupported_local_initializer);
  reject("static int *p[] = {{nullptr, 0}};", "0}", File::unsupported_static_const_array_initializer,
         Block::unsupported_local_initializer);
  reject("static int a[] = {[] = 7};", "] = 7", File::expected_array_designator_index,
         Block::expected_array_designator_index);
  reject("static int a[] = {[n] = 7};", "n]", File::expected_array_designator_index,
         Block::expected_array_designator_index, "int n;");
  reject("static int a[] = {[9 / 0] = 7};", "9 /", File::expected_array_designator_index,
         Block::expected_array_designator_index);
  reject("static int a[] = {[2 = 7};", "= 7", File::expected_array_designator_close,
         Block::expected_array_designator_close);
  reject("static int a[] = {[2] 7};", "7", File::expected_array_designator_equal,
         Block::expected_array_designator_equal);
  reject("static int a[] = {[1 - 2] = 7};", "1 -", File::negative_array_designator, Block::negative_array_designator);
  reject("static int a[2] = {[1 + 1] = 7};", "1 +", File::array_designator_out_of_bounds,
         Block::array_designator_out_of_bounds);
  reject("static int a[2] = {[1] = 7, 89};", "89", File::excess_array_initializer_elements,
         Block::excess_static_array_initializer_elements);
  reject("static int a[2] = {[18446744073709551615ULL] = 7};", "1844", File::array_designator_out_of_bounds,
         Block::array_designator_out_of_bounds);
  reject("static int a[] = {[18446744073709551615ULL] = 7};", "1844", File::dense_array_initializer_too_large,
         Block::dense_static_array_initializer_too_large);

  // A sparse list charges the final extent, including holes, once.
  constexpr std::string_view list = "static int a[] = {[2] = 1, [0] = 2, [2] = 3};";
  const auto space = (ast::u64{1} << 28) - 3 * (target[B::int_].size + 2 * sizeof(ast::ConstId));
  const auto reserve = [](ast::u64 count) { return std::format("static const unsigned char pad[{}];", count); };
  for (const auto& text : {std::format("{} {}", reserve(space), list),
                          std::format("{} void f(void) {{ {} }}", reserve(space), list)}) {
    const auto input = pp::preprocess(text, file);
    check(input.diags.empty() && analyze(input.region), text);
  }
  reject(list, "2] = 1", File::dense_array_initializer_too_large, Block::dense_static_array_initializer_too_large,
         reserve(space + 1));

  // Two rows pay for six scalar values and two row handles.
  const auto room = (ast::u64{1} << 28) - 6 * target[B::int_].size - 2 * sizeof(ast::ConstId) * (2 + 6);
  constexpr std::string_view matrix = "static int a[][3] = {[1] = {7}};";
  for (const auto& text : {std::format("{} {}", reserve(room), matrix),
                           std::format("{} void f(void) {{ {} }}", reserve(room), matrix)}) {
    const auto input = pp::preprocess(text, file);
    check(input.diags.empty() && analyze(input.region), text);
  }
  reject(matrix, "1] = {7}", File::dense_array_initializer_too_large, Block::dense_static_array_initializer_too_large,
         reserve(room + 1));
  reject("static int a[][3] = {{1}, {7}};", "{7}", File::dense_array_initializer_too_large,
         Block::dense_static_array_initializer_too_large, reserve(room + 1));
  reject("static int a[][3] = {[18446744073709551615ULL] = {1}};", "1844",
         File::dense_array_initializer_too_large, Block::dense_static_array_initializer_too_large);
}

// N3096 §§6.6, 6.7.10/17–22. The last initializer for a subobject
// wins. The largest index reached determines an omitted bound.
void automatic_array_designators() {
  using enum c23::IntReturnBodyProblem;
  constexpr auto file = "/c23-unit/designators.c";
  constexpr ast::ItemId item{1};
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
  };
  for (const bool narrow : {false, true}) {
    const auto text = std::format(
        "int f(void) {{ {} = {{ 11, [sizeof(int)] = 33, 44, [1] = 22, 55, "
        "[1 ? 1 : 9 / 0] = 511, 66, [0] = 77, }}; return sizeof a; }}",
        narrow ? "const unsigned char a[7]" : "int a[]");
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->functions.size() == 1 && unit->functions.front().definition, text);
    if (!unit || unit->functions.size() != 1 || !unit->functions.front().definition) continue;
    const auto& fn = *unit->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    check(slots.size() == 1 && in.types.is<ast::TArray>(slots.front().type), text);
    if (slots.size() != 1 || !in.types.is<ast::TArray>(slots.front().type)) continue;
    const auto type = in.types.get<ast::TArray>(slots.front().type);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto byte = ast::builtin(in, ast::Builtin::unsigned_char);
    const auto count = narrow ? 7u : 6u;
    check(type.elem == (narrow ? ast::with_cv(byte, ast::Cv::const_) : integer) &&
          type.bound != ast::ConstId::none && ast::int_bits(in, type.bound) == ast::Bits128{count, 0}, text);
    const auto local = in.ast.get<ast::LocalVar>(slots.front().decl);
    const auto list = in.ast.get<ast::InitList>(local.init.id);
    const auto elems = in.ast.children(list.elems);
    const auto base = fn.begin + 1 + local.init.at;
    check(list.info.type == slots.front().type && elems.size() == count &&
          input.region.site(base).offset == text.find("{ 11"), text);
    if (elems.size() != count) continue;
    constexpr std::array winners{77, 511, 66, 0, 33, 44, 0};
    for (unsigned i = 0; i < count; ++i) {
      auto node = elems[i].id;
      if (!winners[i]) {
        check(in.ast.is<ast::ValueInit>(node) && in.ast.get<ast::ValueInit>(node).info.type == (narrow ? byte : integer) &&
              input.region.site(base + elems[i].at).offset == text.find('}'),
              "zero-initialize holes and the unwritten tail at the closing brace");
        continue;
      }
      if (narrow) {
        check(in.ast.is<ast::ImplicitConversion>(node), text);
        if (!in.ast.is<ast::ImplicitConversion>(node)) continue;
        const auto cast = in.ast.get<ast::ImplicitConversion>(node);
        check(cast.info.type == byte && cast.conversion == ast::ConversionKind::integral && cast.operand.at == 0, text);
        node = cast.operand.id;
      }
      check(in.ast.is<ast::Literal>(node) &&
            in.ast.get<ast::Literal>(node).value == ast::int_value(in, target, integer, winners[i]) &&
            input.region.site(base + elems[i].at).offset == text.find(std::to_string(winners[i])),
            "each normalized slot points at its surviving source operand");
    }
  }

  // Runtime clauses undergo the same assignment conversions as scalar initializers.
  for (const bool boolean : {false, true}) {
    const auto text = std::format(
        "int f(int n) {{ int y = n; {0} ref = y + n; "
        "const {0} a[{1}] = {{ n, n + 2, [4] = 7, [4] = y + n }}; return a[1]; }}",
        boolean ? "bool" : "unsigned char", boolean ? "6" : "");
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->functions.size() == 1 && unit->functions.front().definition, text);
    if (!unit || unit->functions.size() != 1 || !unit->functions.front().definition) continue;
    const auto& fn = *unit->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    check(slots.size() == 4 && stmts.size() == 4, text);
    if (slots.size() != 4 || stmts.size() != 4) continue;
    const auto elem = ast::builtin(in, boolean ? ast::Builtin::bool_ : ast::Builtin::unsigned_char);
    const auto count = boolean ? 6u : 5u;
    const auto array = in.types.get<ast::TArray>(slots[3].type);
    const auto init = in.ast.get<ast::LocalVar>(slots[3].decl).init;
    const auto list = in.ast.get<ast::InitList>(init.id);
    const auto elems = in.ast.children(list.elems);
    const auto base = fn.begin + stmts[2].at + init.at;
    check(array.elem == ast::with_cv(elem, ast::Cv::const_) && array.bound != ast::ConstId::none &&
          ast::int_bits(in, array.bound) == ast::Bits128{count, 0} &&
          list.info.type == slots[3].type && elems.size() == count && input.region.site(base).offset == text.find("{ n"),
          text);
    if (elems.size() != count) continue;
    const auto conversion = boolean ? ast::ConversionKind::boolean : ast::ConversionKind::integral;
    for (unsigned i = 0; i < count; ++i) {
      const auto offset = input.region.site(base + elems[i].at).offset;
      if (i == 2 || i == 3 || i == 5) {
        check(in.ast.is<ast::ValueInit>(elems[i].id) && in.ast.get<ast::ValueInit>(elems[i].id).info.type == elem &&
              offset == text.find('}'), text);
        continue;
      }
      const auto cast = in.ast.get<ast::ImplicitConversion>(elems[i].id);
      check(cast.conversion == conversion && cast.info.type == elem && cast.operand.at == 0, text);
      if (i == 0) {
        check(cast.operand.id == in.ast.get<ast::LocalVar>(slots[1].decl).init.id && offset == text.find("n,"), text);
      } else if (i == 1) {
        const auto sum = in.ast.get<ast::Binary>(cast.operand.id);
        check(sum.op == ast::BinaryOp::add && sum.lhs.id == in.ast.get<ast::LocalVar>(slots[1].decl).init.id &&
              sum.rhs.at == 2 && offset == text.find("n + 2"), text);
      } else {
        check(elems[i].id == in.ast.get<ast::LocalVar>(slots[2].decl).init.id && offset == text.rfind("y + n"), text);
      }
    }
  }
  for (const auto text : {"int f(int x) { int a[] = {x, x+2}; return a[1]; }",
                          "void f(void) { long *a[1] = {}; }",
                          "void f(void) { typedef int *P; P a[2]; }",
                          "int f(int n) { int *p = &n; int **a[] = {&p}; return **a[0]; }",
                          "int f(int n) { const int *a[1] = {}; a[0] = &n; return *a[0]; }",
                          "int f(int n) { int a[] = {1 + ++n, n = 2, [2] = (n += 1)}; return a[0]; }",
                          "int f(int n) { int a[] = {[2] = n++, [2] = 7}; return n; }",
                          "int f(int n) { int a[] = {1 + 2, [2] = 7, [2] = n}; return a[2]; }",
                          "int f(int n) { int a[2] = {n ? (short)n : 5, n && 5}; return a[0]; }"}) {
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->functions.size() == 1 && unit->functions.front().definition, text);
  }

  // N3096 §§6.3.2.1/3, 6.4.5, 6.5.2.1 and 6.7.10. A postfix
  // subscript makes the entire string run part of one scalar clause.
  for (const auto& [spelling, kind] : std::array{
           std::pair{"char", ast::Builtin::char_}, std::pair{"int", ast::Builtin::int_}}) {
    const auto text = std::format(
        R"(int f(int n) {{ {0} a[] = {{"a" "b"[n], "xy"[0],}}; {0} ref = "a" "b"[n]; return a[1]; }})",
        spelling);
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->functions.size() == 1 && unit->functions.front().definition, text);
    if (!unit || unit->functions.size() != 1 || !unit->functions.front().definition) continue;
    const auto& fn = *unit->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto element = ast::builtin(in, kind);
    const auto type = ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, 2));
    check(slots.size() == 3 && slots[1].type == type && slots[2].type == element, text);
    if (slots.size() != 3) continue;
    const auto init = in.ast.get<ast::LocalVar>(slots[1].decl).init;
    const auto list = in.ast.get<ast::InitList>(init.id);
    const auto cells = in.ast.children(list.elems);
    const auto base = fn.begin + 1 + init.at;
    check(list.info.type == type && cells.size() == 2 && input.region.site(base).offset == text.find("{\"a\""), text);
    if (cells.size() != 2) continue;
    check(cells[0].id == in.ast.get<ast::LocalVar>(slots[2].decl).init.id &&
          input.region.site(base + cells[0].at).offset == text.find("\"a\"") && in.ast.width(cells[0].id) == 5 &&
          input.region.site(base + cells[1].at).offset == text.find("\"xy\"") && in.ast.width(cells[1].id) == 4,
          "the indexed literal uses the scalar conversion and each clause retains its source span");
    check(in.ast.is<ast::ImplicitConversion>(cells[0].id), text);
    if (!in.ast.is<ast::ImplicitConversion>(cells[0].id)) continue;
    const auto converted = in.ast.get<ast::ImplicitConversion>(cells[0].id);
    if (kind == ast::Builtin::int_) {
      check(converted.info.type == element && converted.conversion == ast::ConversionKind::integral, text);
      continue;
    }
    check(converted.info.type == element && converted.conversion == ast::ConversionKind::lvalue_to_rvalue &&
          in.ast.is<ast::Unary>(converted.operand.id), text);
    if (!in.ast.is<ast::Unary>(converted.operand.id)) continue;
    const auto deref = in.ast.get<ast::Unary>(converted.operand.id);
    const auto add = in.ast.get<ast::Binary>(deref.operand.id);
    const auto decay = in.ast.get<ast::ImplicitConversion>(add.lhs.id);
    const auto index = in.ast.get<ast::ImplicitConversion>(add.rhs.id);
    check(deref.op == ast::UnaryOp::deref && add.op == ast::BinaryOp::add &&
          decay.conversion == ast::ConversionKind::array_to_pointer && in.ast.width(decay.operand.id) == 2 &&
          index.conversion == ast::ConversionKind::lvalue_to_rvalue &&
          in.ast.get<ast::LocalRef>(index.operand.id).local == 0 &&
          input.region.site(base + cells[0].at + add.rhs.at).offset == text.find("n]"), text);
  }

  // N3096 §§6.3.2.1, 6.7.10. Pointer elements use scalar conversions.
  // A const element qualifies the pointer after the array decays.
  {
    constexpr std::string_view text =
        "int use(int *const *); int f(int n) { "
        "int *const a[] = { [2] = 0, nullptr, [0] = &n }; "
        R"(const char *words[3] = {"ab", "a" "b"}; return use(a); })";
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->functions.size() == 2 && unit->functions.back().definition, text);
    if (unit && unit->functions.size() == 2 && unit->functions.back().definition) {
      const auto& fn = *unit->functions.back().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_));
      const auto fixed = ast::with_cv(pointer, ast::Cv::const_);
      const auto character = ast::builtin(in, ast::Builtin::char_);
      const auto word = ast::pointer_to(in, ast::with_cv(character, ast::Cv::const_));
      const auto four = ast::int_value(in, target, target.size_type, 4);
      const auto three = ast::int_value(in, target, target.size_type, 3);
      check(slots.size() == 3 && slots[1].type == ast::array_of(in, target, fixed, four) &&
            slots[2].type == ast::array_of(in, target, word, three), text);
      if (slots.size() == 3) {
        const auto init = in.ast.get<ast::LocalVar>(slots[1].decl).init;
        const auto list = in.ast.get<ast::InitList>(init.id);
        const auto elems = in.ast.children(list.elems);
        check(list.info.type == slots[1].type && elems.size() == 4, text);
        if (elems.size() == 4) {
          const auto address = in.ast.get<ast::Unary>(elems[0].id);
          check(address.op == ast::UnaryOp::address_of && address.info.type == pointer &&
                in.ast.get<ast::LocalRef>(address.operand.id).local == 0 &&
                in.ast.get<ast::ValueInit>(elems[1].id).info.type == pointer, text);
          for (unsigned i : {2u, 3u}) {
            const auto cast = in.ast.get<ast::ImplicitConversion>(elems[i].id);
            check(cast.conversion == ast::ConversionKind::null_pointer && cast.info.type == pointer &&
                  in.ast.get<ast::Literal>(cast.operand.id).info.type ==
                      ast::builtin(in, i == 2 ? ast::Builtin::int_ : ast::Builtin::nullptr_t), text);
          }
          constexpr std::array markers{"&n", "}", "0,", "nullptr"};
          for (unsigned i = 0; i < elems.size(); ++i)
            check(input.region.site(fn.begin + 1 + init.at + elems[i].at).offset == text.find(markers[i]), text);
        }
        const auto strings = in.ast.get<ast::LocalVar>(slots[2].decl).init;
        const auto words = in.ast.children(in.ast.get<ast::InitList>(strings.id).elems);
        check(words.size() == 3, text);
        if (words.size() == 3) {
          const auto add_const = in.ast.get<ast::ImplicitConversion>(words[0].id);
          const auto decay = in.ast.get<ast::ImplicitConversion>(add_const.operand.id);
          check(add_const.conversion == ast::ConversionKind::qualification && add_const.info.type == word &&
                decay.conversion == ast::ConversionKind::array_to_pointer &&
                decay.info.type == ast::pointer_to(in, character) && in.ast.is<ast::Literal>(decay.operand.id) &&
                in.ast.get<ast::ValueInit>(words[2].id).info.type == word, text);
          const auto second = in.ast.get<ast::ImplicitConversion>(words[1].id);
          const auto adjacent = in.ast.get<ast::ImplicitConversion>(second.operand.id);
          check(in.ast.get<ast::Literal>(decay.operand.id).value == in.ast.get<ast::Literal>(adjacent.operand.id).value,
                "equivalent spellings share their string constant");
        }
      }
      const auto call = in.ast.get<ast::Call>(returned_expression(in, fn));
      const auto args = in.ast.children(call.args);
      check(args.size() == 1 && in.ast.get<ast::ImplicitConversion>(args.front().id).conversion ==
            ast::ConversionKind::array_to_pointer &&
            in.ast.get<ast::ImplicitConversion>(args.front().id).info.type == ast::pointer_to(in, fixed), text);
    }
  }

  // N3096 §6.7.10 and N3220 §6.7.11. The surviving expressions are
  // stored in element order. The overwritten decrement is absent.
  constexpr std::string_view effects =
      "int next(void); int f(int n) { unsigned char a[] = { [2] = n--, [3] = n = 2, 1 + next(), "
      "[0] = n++, next(), [2] = (n += 1, n) }; return a[0]; }";
  const auto source = pp::preprocess(session, effects, file);
  const auto parsed = analyze(source.region);
  check(source.diags.empty() && parsed && parsed->functions.size() == 2 && parsed->functions.back().definition,
        effects);
  if (parsed && parsed->functions.size() == 2 && parsed->functions.back().definition) {
    const auto& fn = *parsed->functions.back().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto byte = ast::builtin(in, ast::Builtin::unsigned_char);
    const auto type = ast::array_of(in, target, byte, ast::int_value(in, target, target.size_type, 5));
    check(slots.size() == 2 && slots[1].type == type, effects);
    if (slots.size() == 2) {
      const auto init = in.ast.get<ast::LocalVar>(slots[1].decl).init;
      const auto list = in.ast.get<ast::InitList>(init.id);
      const auto elems = in.ast.children(list.elems);
      constexpr std::array markers{"n++", "next(), [2]", "(n +=", "n = 2", "1 + next"};
      check(list.info.type == type && elems.size() == markers.size(), effects);
      if (elems.size() == markers.size()) {
        const auto operand = [&](unsigned i) {
          const auto cast = in.ast.get<ast::ImplicitConversion>(elems[i].id);
          check(cast.info.type == byte && cast.conversion == ast::ConversionKind::integral && cast.operand.at == 0 &&
                source.region.site(fn.begin + 1 + init.at + elems[i].at).offset == effects.find(markers[i]), effects);
          return cast.operand.id;
        };
        const auto update = in.ast.get<ast::Unary>(operand(0));
        const auto call = operand(1);
        const auto group = in.ast.get<ast::Paren>(operand(2));
        const auto comma = in.ast.get<ast::OrderedBinary>(group.operand.id);
        const auto discarded = in.ast.get<ast::ImplicitConversion>(comma.lhs.id);
        const auto read = in.ast.get<ast::ImplicitConversion>(comma.rhs.id);
        const auto store = in.ast.get<ast::ScalarAssign>(operand(3));
        const auto sum = in.ast.get<ast::Binary>(operand(4));
        check(update.op == ast::UnaryOp::post_inc && in.ast.get<ast::LocalRef>(update.operand.id).local == 0 &&
              in.ast.get<ast::Call>(call).function == parsed->functions.front().declaration.entity &&
              sum.op == ast::BinaryOp::add && sum.rhs.id == call && sum.rhs.at == 2 &&
              store.op == ast::AssignOp::assign && in.ast.get<ast::LocalRef>(store.lhs.id).local == 0, effects);
        check(comma.op == ast::OrderedOp::comma && comma.rhs.at == 4 &&
              discarded.conversion == ast::ConversionKind::to_void &&
              in.ast.get<ast::ScalarAssign>(discarded.operand.id).op == ast::AssignOp::add &&
              read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
              in.ast.get<ast::LocalRef>(read.operand.id).local == 0, effects);
      }
    }
  }

  constexpr std::string_view limit =
      "int f(void) { int a[] = { [4095] = 1, [4095] = 2, [0] = 3 }; return sizeof a; }";
  const auto at_limit = pp::preprocess(session, limit, file);
  const auto accepted = analyze(at_limit.region);
  check(at_limit.diags.empty() && accepted && accepted->functions.size() == 1 && accepted->functions.front().definition,
        "replacing the last permitted element does not consume another expansion slot");

  const auto reject = [&](std::string_view declaration, std::string_view marker, auto expected) {
    const auto text = std::format("int f(int n) {{ {} return 0; }}", declaration);
    const auto input = pp::preprocess(session, text, file);
    const auto unit = analyze(input.region);
    const auto* error = unit ? nullptr : std::get_if<c23::IntReturnBodyError>(&unit.error().failure);
    check(input.diags.empty() && error && has_return_problem(*error, expected) && unit.error().at.item == item &&
          error->token == unit.error().at.offset && input.region.site(error->token).offset == text.rfind(marker), text);
  };
  reject("int a[] = {[2] = {n, 42}, [2] = {3}};", "42", unsupported_local_initializer);
  reject("int *p[] = {{&n, nullptr}};", "nullptr", unsupported_local_initializer);
  reject("int a[2][2] = {{{n, 42}}};", "42", unsupported_local_initializer);
  reject("int a[1] = {{n}, {7}};", "{7}", excess_local_array_initializer_elements);
  reject(R"(char a[1] = {"ab"[0], 9};)", "9", excess_local_array_initializer_elements);
  reject(R"(int a[] = {"ab"[missing]};)", "missing", unsupported_local_initializer);
  reject(R"(static int a[1] = {"ab"[0]};)", "\"ab\"", unsupported_local_initializer);
  reject("int *a[] = {1};", "1", c23::IntExpressionProblem::nonzero_pointer_assignment);
  reject("int *a[] = {nullptr, 0, [1] = 7};", "7", c23::IntExpressionProblem::nonzero_pointer_assignment);
  reject("static int *a[] = {&n};", "n}", c23::IntExpressionProblem::unsupported_address_operand);
  reject("static int *a[] = {7};", "7", c23::IntExpressionProblem::nonzero_pointer_assignment);
  reject("static int *const a[1] = {}; a[0] = 0;", "[0]", unmodifiable_indexed_target);
  reject("short *a[] = {&n};", "&n", unsupported_local_initializer);
  reject("const int *p = &n; int *a[] = {p};", "p}", unsupported_local_initializer);
  reject("int *const a[1] = {}; a[0] = 0;", "[0]", unmodifiable_indexed_target);
  reject("int *a[1] = {&n, nullptr};", "nullptr", excess_local_array_initializer_elements);
  reject("int *a[] = {[4096] = &n};", "4096", unsupported_local_declarator);
  const auto stars = std::string(127, '*');
  const auto deepest = pp::preprocess(session, "void f(void) { int " + stars + "a[1]; }", file);
  check(deepest.diags.empty() && analyze(deepest.region), "reserve one level for decay at pointer depth 127");
  reject("int *" + stars + "a[1];", "[", unsupported_local_declarator);
  reject("typedef int *P; P " + stars + "a[1];", "[", unsupported_local_declarator);
  reject("int a[] = { [] = 7 };", "] =", expected_array_designator_index);
  reject("int a[] = { [n] = 7 };", "n]", expected_array_designator_index);
  reject("int a[] = { [1 ? 0 : n] = 7 };", "n]", expected_array_designator_index);
  reject("int a[] = { [9 / 0] = 7 };", "9 /", expected_array_designator_index);
  reject("int a[] = { [2 };", "};", expected_array_designator_close);
  reject("int a[] = { [2 = 7 };", "= 7", expected_array_designator_close);
  reject("int a[] = { [2] 7 };", "7", expected_array_designator_equal);
  reject("int a[] = { [1 - 2] = 7 };", "1 -", negative_array_designator);
  reject("int a[4] = { [2 + 2] = 7 };", "2 +", array_designator_out_of_bounds);
  reject("int a[4] = { [18446744073709551615ULL] = 7 };", "1844", array_designator_out_of_bounds);
  // N3096 §6.7.10. A designator resets the next position even when
  // the previous clause initialized the last element. Diagnose the first
  // excess expression, or the index itself for an invalid designator.
  constexpr std::string_view reset = "void f(void) { int a[3] = {[2] = 7, [0] = 1, 2, 3,}; }";
  const auto restart = pp::preprocess(session, reset, file);
  check(restart.diags.empty() && analyze(restart.region), reset);
  reject("int a[3] = {[2] = 7, [0] = 1, 2, 3, -n, 5};", "-n", excess_local_array_initializer_elements);
  reject("int a[2] = {1, 2, [1 + 1] = 3};", "1 +", array_designator_out_of_bounds);
  reject("int a[2] = {1, 2, (n + 1), 4};", "(n +", excess_local_array_initializer_elements);
  reject("int a[4] = { [3] = 7, 89 };", "89", excess_local_array_initializer_elements);
  reject("int a[] = { [2] = missing, [2] = 7 };", "missing", unsupported_local_initializer);
  reject("int a[] = { [2] = &n, [2] = 7 };", "&n", unsupported_local_initializer);
  reject("int a[3] = { [2] = a[0], [2] = 7 };", "a[0]", self_initializer);
  reject("int a[] = { [4096] = 7 };", "4096", unsupported_local_declarator);
  reject("int a[] = { [4095] = 7, 89 };", "89", unsupported_local_declarator);
  reject("int a[2]; int b[] = { [4094] = 7 };", "4094", unsupported_local_declarator);
}

// N3096 §§6.3.2.1, 6.5.3.2 and 6.7.3. Address-of keeps the
// selected array object and its qualification through transparent grouping.
void fixed_array_addresses() {
  using B = ast::Builtin;
  using K = ast::ConversionKind;
  const auto& target = ast::x86_64_linux;
  constexpr auto file = "/c23-unit/array-address.c";
  ast::Interners in;
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  const auto integer = ast::builtin(in, B::int_);
  const auto three = ast::int_value(in, target, target.size_type, 3);
  const auto row = ast::array_of(in, target, integer, three);
  const auto frozen = ast::array_of(in, target, ast::with_cv(integer, ast::Cv::const_), three);
  const auto common = ast::pointer_to(in, frozen);
  constexpr std::string_view text =
      "int f(int n) { int a[3]; const int b[3] = {}; "
      "const void *p = n ? &_Generic(n++, int: (a)) : &((b)); return &b == &a; }";
  const auto input = pp::preprocess(session, text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->functions.size() == 1 && unit->functions.front().definition, text);
  if (unit && unit->functions.size() == 1 && unit->functions.front().definition) {
    const auto& fn = *unit->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    check(slots.size() == 4 && slots[1].type == row && slots[2].type == frozen, text);
    if (slots.size() == 4) {
      const auto init = in.ast.get<ast::LocalVar>(slots[3].decl).init;
      const auto erased = in.ast.get<ast::ImplicitConversion>(init.id);
      const auto choice = in.ast.get<ast::Conditional>(erased.operand.id);
      const auto adjusted = in.ast.get<ast::ImplicitConversion>(choice.then_.id);
      const auto address = in.ast.get<ast::Unary>(adjusted.operand.id);
      const auto selected = in.ast.get<ast::Paren>(address.operand.id);
      const auto grouped = in.ast.get<ast::Paren>(selected.operand.id);
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      const auto start = fn.begin + stmts[2].at + init.at + choice.then_.at + address.operand.at;
      check(erased.conversion == K::pointer && erased.info.type ==
            ast::pointer_to(in, ast::builtin(in, B::void_, ast::Cv::const_)) &&
            choice.info.type == common && adjusted.conversion == K::qualification && adjusted.info.type == common &&
            address.op == ast::UnaryOp::address_of && address.info.type == ast::pointer_to(in, row) &&
            selected.form == ast::GroupingForm::generic_selection && selected.info.type == row &&
            selected.info.category == ast::ValueCategory::lvalue && grouped.info.type == row &&
            in.ast.get<ast::LocalRef>(grouped.operand.id).local == 1 &&
            input.region.site(start).offset == text.find("_Generic") &&
            input.region.site(start + selected.operand.at).offset == text.find("(a)"), text);
      const auto rhs = in.ast.get<ast::Unary>(choice.else_.id);
      check(rhs.op == ast::UnaryOp::address_of && rhs.info.type == common &&
            in.ast.get<ast::Paren>(rhs.operand.id).info.type == frozen, text);
      const auto result = in.ast.get<ast::ImplicitConversion>(returned_expression(in, fn));
      const auto equal = in.ast.get<ast::Binary>(result.operand.id);
      const auto qualify = in.ast.get<ast::ImplicitConversion>(equal.rhs.id);
      check(result.info.type == integer && equal.op == ast::BinaryOp::eq &&
            in.ast.get<ast::Unary>(equal.lhs.id).info.type == common &&
            qualify.conversion == K::qualification && qualify.info.type == common, text);
    }
  }

  constexpr std::string_view stride = "long f(int i) { int m[2][3]; return &m[i++] - m; }";
  const auto rows = pp::preprocess(session, stride, file);
  const auto body = analyze(rows.region);
  check(rows.diags.empty() && body && body->functions.size() == 1 && body->functions.front().definition, stride);
  if (body && body->functions.size() == 1 && body->functions.front().definition) {
    const auto& fn = *body->functions.front().definition;
    const auto diff = in.ast.get<ast::Binary>(returned_expression(in, fn));
    const auto address = in.ast.get<ast::Unary>(diff.lhs.id);
    const auto element = in.ast.get<ast::Unary>(address.operand.id);
    const auto add = in.ast.get<ast::Binary>(element.operand.id);
    const auto step = in.ast.get<ast::Unary>(add.rhs.id);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    const auto start = fn.begin + stmts.back().at + 1 + address.operand.at + element.operand.at + add.rhs.at;
    check(diff.op == ast::BinaryOp::sub && diff.info.type == ast::builtin(in, target.ptrdiff_type) &&
          address.op == ast::UnaryOp::address_of && address.info.type == ast::pointer_to(in, row) &&
          element.op == ast::UnaryOp::deref && element.info.type == row && add.info.type == address.info.type &&
          step.op == ast::UnaryOp::post_inc && in.ast.get<ast::LocalRef>(step.operand.id).local == 0 &&
          rows.region.site(start).offset == stride.find("i++"), stride);
  }

  constexpr std::string_view storage = "int a[3]; static void *p = &a + 1;";
  const auto tokens = pp::preprocess(session, storage, file);
  const auto objects = analyze(tokens.region);
  check(tokens.diags.empty() && objects && objects->objects.size() == 2, storage);
  if (objects && objects->objects.size() == 2) {
    const auto base = in.intern_value(ast::VEntity{objects->objects.front().entity});
    const auto empty = in.intern_seq(std::span<const ast::u32>{});
    const auto& p = objects->objects.back();
    check(p.initializer && p.initializer->value == in.intern_value(ast::VLvalue{base, empty, 12}),
          "one past the whole array uses the array stride without selecting an element");
  }
}

// N3096 §§6.5.15 and 6.7.3. In the Clang profile a mismatch in
// array qualification produces void * and a warning at the conditional.
// Scalar pointees still compose their qualifications in every profile.
void array_conditional_profiles() {
  using K = ast::ConversionKind;
  constexpr auto file = "/c23-unit/array-conditional.c";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  const auto integer = ast::builtin(in, ast::Builtin::int_);
  const auto erased = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
  const auto bound = ast::int_value(in, target, target.size_type, 2);
  HeaderHost host;
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    auto mutable_type = integer;
    auto frozen_type = ast::with_cv(integer, ast::Cv::const_);
    std::string dimensions;
    for (unsigned rank = 0; rank <= 3; ++rank) {
      if (rank) {
        dimensions += "[2]";
        mutable_type = ast::array_of(in, target, mutable_type, bound);
        frozen_type = ast::array_of(in, target, frozen_type, bound);
      }
      const auto text = std::format(
          "void f(int n) {{ int a{0}, b{0}; const int c{0} = {{}}, d{0} = {{}}; "
          "n ? &a : &c; n ? &c : &a; n ? &a : &b; n ? &c : &d; "
          "n ? (n ? &b : &d) : nullptr; }}", dimensions);
      const auto input = pp::preprocess(session, text, file);
      std::vector<std::size_t> warnings;
      const auto report = [&](ast::u32 token, lex::Warning warning, std::string_view message) {
        check(warning == lex::Warning::pointer_type_mismatch && !message.empty() && token < input.region.size(), text);
        if (token < input.region.size()) warnings.push_back(input.region.site(token).offset);
      };
      const auto unit = c23::analyze_translation_unit(in, target, mode, ast::seed(file), ast::ItemId{1},
          input.region, &arena, {}, false, {}, {}, c23::ReportWarning{report});
      const bool mismatch = rank && mode == ast::Compatibility::clang;
      std::vector<std::size_t> expected;
      if (mismatch) expected = {text.find("? &a : &c"), text.find("? &c : &a"), text.find("? &b : &d")};
      std::ranges::sort(warnings);
      check(warnings == expected && input.diags.empty() && unit && unit->functions.size() == 1 &&
            unit->functions.front().definition, text);
      if (!unit || unit->functions.size() != 1 || !unit->functions.front().definition) continue;
      const auto& fn = *unit->functions.front().definition;
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      check(stmts.size() == 7, text);
      if (stmts.size() != 7) continue;
      const auto choice = [&](unsigned index) {
        const auto expr = in.ast.get<ast::ExprStmt>(stmts[index].id).expr;
        const auto discard = in.ast.get<ast::ImplicitConversion>(expr.id);
        check(discard.conversion == K::to_void && in.ast.is<ast::Conditional>(discard.operand.id), text);
        return in.ast.get<ast::Conditional>(discard.operand.id);
      };
      const auto writable = ast::pointer_to(in, mutable_type);
      const auto frozen = ast::pointer_to(in, frozen_type);
      const auto common = mismatch ? erased : frozen;
      for (const auto index : {2u, 3u}) {
        const auto branch = choice(index);
        const auto left = index == 2 ? branch.then_ : branch.else_;
        const auto right = index == 2 ? branch.else_ : branch.then_;
        const auto conversion = in.ast.get<ast::ImplicitConversion>(left.id);
        check(branch.info.type == common && branch.info.category == ast::ValueCategory::prvalue &&
              branch.then_.at == 2 && branch.else_.at == 5 && conversion.info.type == common &&
              conversion.conversion == (mismatch ? K::pointer : K::qualification) &&
              in.ast.get<ast::Unary>(conversion.operand.id).info.type == writable, text);
        if (mismatch) {
          const auto other = in.ast.get<ast::ImplicitConversion>(right.id);
          check(other.conversion == K::pointer && other.info.type == erased &&
                in.ast.get<ast::Unary>(other.operand.id).info.type == frozen, text);
        } else {
          check(in.ast.get<ast::Unary>(right.id).info.type == frozen, text);
        }
      }
      check(choice(4).info.type == writable && choice(5).info.type == frozen, text);
      const auto outer = choice(6);
      const auto group = in.ast.get<ast::Paren>(outer.then_.id);
      check(outer.info.type == common && in.ast.get<ast::Conditional>(group.operand.id).info.type == common &&
            in.ast.get<ast::ImplicitConversion>(outer.else_.id).conversion == K::null_pointer, text);
    }
  }
}

// N3096 §§6.5.2.1, 6.7.6.1–2 and 6.7.8. In (*p)[2] the pointer
// designates the entire row, including when its type is named by a typedef.
void local_row_pointers() {
  constexpr auto file = "/c23-unit/row-pointer.c";
  constexpr ast::ItemId item{1};
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
  };
  constexpr std::string_view text =
      "typedef int Row[2]; int f(int i) { int a[2] = {1, 2}, (*p)[2] = &a; "
      "typedef int (*Handle)[1 + 1]; Handle h = p; Row *q = h; int (**link)[2] = &p; "
      "int m[3][2] = {}; int (*whole)[3][2] = &m; "
      "const int (*const view)[2] = m; return view[i][1]; }";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  const auto integer = ast::builtin(in, ast::Builtin::int_);
  const auto leaf = ast::with_cv(integer, ast::Cv::const_);
  const auto array = [&](ast::QualType element, unsigned count) {
    return ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, count));
  };
  const auto row = array(integer, 2);
  const auto pointer = ast::pointer_to(in, row);
  const auto matrix = array(row, 3);
  const auto frozen = array(leaf, 2);
  const auto view = ast::pointer_to(in, frozen);
  check(input.diags.empty() && unit && unit->functions.size() == 1 && unit->functions.front().definition, text);
  if (unit && unit->functions.size() == 1 && unit->functions.front().definition) {
    const auto& fn = *unit->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const std::array expected{integer, row, pointer, pointer, pointer, ast::pointer_to(in, pointer),
                              matrix, ast::pointer_to(in, matrix), ast::with_cv(view, ast::Cv::const_)};
    check(slots.size() == expected.size(), text);
    if (slots.size() == expected.size()) {
      for (unsigned i = 0; i < slots.size(); ++i) check(in.canonical(slots[i].type) == expected[i], text);
      const auto init = in.ast.get<ast::LocalVar>(slots[2].decl).init;
      const auto address = in.ast.get<ast::Unary>(init.id);
      check(address.op == ast::UnaryOp::address_of && address.info.type == pointer &&
            in.ast.get<ast::LocalRef>(address.operand.id).local == 1, text);
      const auto read = in.ast.get<ast::ImplicitConversion>(returned_expression(in, fn));
      const auto cell = in.ast.get<ast::Unary>(read.operand.id);
      const auto column = in.ast.get<ast::Binary>(cell.operand.id);
      const auto decay = in.ast.get<ast::ImplicitConversion>(column.lhs.id);
      const auto selected = in.ast.get<ast::Unary>(decay.operand.id);
      const auto advance = in.ast.get<ast::Binary>(selected.operand.id);
      const auto load = in.ast.get<ast::ImplicitConversion>(advance.lhs.id);
      check(load.conversion == ast::ConversionKind::lvalue_to_rvalue && load.info.type == view &&
            in.ast.get<ast::LocalRef>(load.operand.id).local == 8 &&
            advance.op == ast::BinaryOp::add && advance.info.type == view && selected.info.type == frozen &&
            decay.conversion == ast::ConversionKind::array_to_pointer && decay.info.type == ast::pointer_to(in, leaf) &&
            column.info.type == decay.info.type && cell.info.type == leaf && read.info.type == integer, text);
    }
  }
  constexpr std::string_view size =
      "unsigned long f(void) { typedef int Row[2]; static Row *p; static int (*q)[2]; return sizeof *p; }";
  const auto tokens = pp::preprocess(size, file);
  const auto parsed = analyze(tokens.region);
  check(tokens.diags.empty() && parsed && parsed->functions.size() == 1 && parsed->functions.front().definition, size);
  if (parsed && parsed->functions.size() == 1 && parsed->functions.front().definition) {
    const auto& fn = *parsed->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    check(slots.size() == 2 && fn.static_locals.size() == 2 && in.canonical(slots[0].type) == pointer &&
          slots[1].type == pointer && in.ast.get<ast::Literal>(returned_expression(in, fn)).value ==
              ast::int_value(in, target, target.size_type, 8), size);
  }

  using enum c23::IntReturnBodyProblem;
  const auto reject = [&](std::string_view code, std::string_view marker, auto reason) {
    const auto bad = pp::preprocess(code, file);
    const auto result = analyze(bad.region);
    const auto* error = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
    check(bad.diags.empty() && error && has_return_problem(*error, reason) && result.error().at.item == item &&
          bad.region.site(result.error().at.offset).offset == code.rfind(marker), code);
  };
  reject("void f(void) { int a[2], (*p)[3] = &a; }", "&a", unsupported_local_initializer);
  reject("void f(void) { const int a[2] = {}; int (*p)[2] = &a; }", "&a", unsupported_local_initializer);
  reject("int f(void) { const int (*p)[2] = 0; return p[0][1] = 3; }", "=",
         c23::IntExpressionProblem::invalid_assignment_target);
  reject("void f(void) { int (*const p)[2] = 0; p = 0; }", "p =", unsupported_while_assignment_target);
  reject("void f(void) { int (*p)[]; }", "]", unsupported_local_declarator);
  reject("void f(int n) { int (*p)[n]; }", "n]", unsupported_local_declarator);
  reject("void f(void) { typedef int (*P)[2][3 - 3]; }", "3 -", unsupported_local_declarator);
  reject("void f(void) { int (*p)[-1]; }", "-", unsupported_local_declarator);
  std::string rank;
  for (unsigned i = 0; i < 32; ++i) rank += "[1]";
  const auto stars = std::string(128, '*');
  const auto limit = "void f(void) { int (*ptr)[2]; int (*large)[4097]; int (" + stars + "p)" + rank + "; }";
  const auto valid = pp::preprocess(limit, file);
  check(valid.diags.empty() && analyze(valid.region), limit);
  const auto via_alias = "void f(void) { typedef int (*P)" + rank + "; P " + stars.substr(1) + "p; }";
  const auto alias = pp::preprocess(via_alias, file);
  check(alias.diags.empty() && analyze(alias.region), via_alias);
  reject("void f(void) { typedef int (*P)[2]; P " + stars + "p; }", "*p", unsupported_local_declarator);
  reject("void f(void) { int (*p)" + rank + "[1]; }", "[1]", unsupported_local_declarator);
  reject("void f(void) { int (" + stars + "*p)[2]; }", "(*", unsupported_local_declarator);
}

// N3096 §§6.3.2.1, 6.5.2.1, 6.5.3.4, 6.7.6.2 and 6.7.10.
// Each subscript decays just its own array and designates one element.
void automatic_matrix_objects() {
  constexpr auto file = "/c23-unit/matrix.c";
  constexpr ast::ItemId item{1};
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
  };
  // N3096 §§6.7.6.2 and 6.7.10. Only the outer extent is
  // unknown. It follows the greatest row reached, even after a reset.
  struct Inferred { std::string_view type, inner, written, expanded; unsigned count; };
  for (const auto& [type, inner, written, expanded, count] : std::array{
           Inferred{"int", "[2]", "{{1}}", "{{1,0}}", 1},
           Inferred{"int", "[2]", "{{1,2}}", "{{1,2}}", 1},
           Inferred{"int", "[2]", "{{1,2},{3,4}}", "{{1,2},{3,4}}", 2},
           Inferred{"int", "[2]", "{1,2,3,}", "{{1,2},{3,0}}", 2},
           Inferred{"const int", "[2]", "{[3]={7},[0]={1}}", "{{1,0},{},{},{7,0}}", 4},
           Inferred{"int", "[2]", "{[3][0]=7,8,[0]={1},2}", "{{1,0},{2,0},{},{7,8}}", 4},
           Inferred{"int", "[2]", "{[1][1]=5,6}", "{{},{0,5},{6,0}}", 3},
           Inferred{"int", "[2][2]", "{{{1}},{{2},{3}}}", "{{{1,0},{}},{{2,0},{3,0}}}", 2},
           Inferred{"char", "[4]", R"({"abc","de"})", "{{97,98,99,0},{100,101,0,0}}", 2}}) {
    const auto code = std::format(
        "static {0} reference[{4}]{1} = {3}; {0} actual[]{1} = {2}; "
        "void f(void) {{ {0} a[]{1} = {2}; static {0} b[]{1} = {2}; }}", type, inner, written, expanded, count);
    const auto tokens = pp::preprocess(code, file);
    const auto result = analyze(tokens.region);
    check(tokens.diags.empty() && result && result->objects.size() == 2 && result->functions.size() == 1 &&
          result->functions[0].definition, code);
    if (!result || result->objects.size() != 2 || result->functions.size() != 1 ||
        !result->functions[0].definition) continue;
    const auto& reference = result->objects[0];
    const auto& actual = result->objects[1];
    const auto slots = in.seqs.elements(result->functions[0].definition->body.locals);
    check(actual.type == reference.type && actual.first_bound == actual.first_token &&
          reference.initializer && actual.initializer && reference.initializer->value == actual.initializer->value &&
          slots.size() == 2 && slots[0].type == reference.type && slots[1].type == reference.type &&
          in.ast.get<ast::StaticVar>(slots[1].decl).value == reference.initializer->value, code);
    if (slots.size() == 2) {
      const auto init = in.ast.get<ast::LocalVar>(slots[0].decl).init;
      const auto list = in.ast.get<ast::InitList>(init.id);
      check(list.info.type == reference.type && in.ast.children(list.elems).size() == count, code);
    }
  }

  // N3096 §§6.4.5 and 6.7.10. A string initializes one complete
  // character row, even when a prior initializer filled that row.
  struct Strings { std::string_view type, shape, written, expanded; };
  for (const auto& [type, shape, written, expanded] : std::array{
           Strings{"char", "[2][4]", R"({"abc", "de"})", "{{97,98,99,0},{100,101,0,0}}"},
           Strings{"char", "[2][4]", R"({{"a\0" "b",}, "de"})", "{{97,0,98,0},{100,101,0,0}}"},
           Strings{"signed char", "[2][2]", R"({"\377x", {1,2}})", "{{-1,120},{1,2}}"},
           Strings{"const unsigned char", "[2][2]", R"({{1,2}, {"\377x"}})", "{{1,2},{255,120}}"},
           Strings{"char", "[2][4]", R"({[0]="abcd", [0]="x", "y"})", "{{120,0,0,0},{121,0,0,0}}"},
           Strings{"char", "[2][3]", R"({[1]="abc", [1][1]=90})", "{{},{97,90,99}}"},
           Strings{"char", "[2][2][3]", R"({{"ab","c"}, [1][1]="def"})", "{{{97,98,0},{99,0,0}},{{},{100,101,102}}}"}}) {
    const auto code = std::format(
        "static {0} reference{1} = {3}; {0} names{1} = {2}; "
        "void f(void) {{ {0} local{1} = {2}; static {0} saved{1} = {2}; }}", type, shape, written, expanded);
    const auto tokens = pp::preprocess(code, file);
    const auto parsed = analyze(tokens.region);
    check(tokens.diags.empty() && parsed && parsed->objects.size() == 2 && parsed->functions.size() == 1 &&
          parsed->functions[0].definition, code);
    if (!parsed || parsed->objects.size() != 2 || parsed->functions.size() != 1 ||
        !parsed->functions[0].definition) continue;
    const auto& fn = *parsed->functions[0].definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto& ref = parsed->objects[0];
    const auto& names = parsed->objects[1];
    check(slots.size() == 2 && slots[0].type == ref.type && slots[1].type == ref.type && names.type == ref.type &&
          ref.initializer && names.initializer && ref.initializer->value == names.initializer->value &&
          in.ast.get<ast::StaticVar>(slots[1].decl).value == ref.initializer->value, code);
    if (slots.size() != 2 || shape != "[2][4]") continue;
    const auto init = in.ast.get<ast::LocalVar>(slots[0].decl).init;
    const auto rows = in.ast.children(in.ast.get<ast::InitList>(init.id).elems);
    check(rows.size() == 2, code);
    if (rows.size() != 2) continue;
    const auto start = code.find(written, code.find("local["));
    const auto check_row = [&](unsigned i, std::string_view marker, unsigned width, std::initializer_list<int> bytes) {
      const auto row = in.ast.get<ast::InitList>(rows[i].id);
      const auto cells = in.ast.children(row.elems);
      check(cells.size() == 4, code);
      for (unsigned j = 0; j < cells.size(); ++j) {
        const auto id = cells[j].id;
        if (j >= bytes.size()) {
          check(in.ast.is<ast::ValueInit>(id), code);
          continue;
        }
        const auto byte = in.ast.get<ast::Literal>(id);
        check(byte.info.type == ast::builtin(in, ast::Builtin::char_) &&
              byte.value == ast::int_value(in, target, ast::Builtin::char_, bytes.begin()[j]) &&
              in.ast.width(id) == width &&
              tokens.region.site(fn.begin + 1 + init.at + rows[i].at + cells[j].at).offset == code.find(marker, start),
              code);
      }
    };
    if (written.contains("[0]")) {
      check_row(0, R"("x")", 1, {'x', 0});
      check_row(1, R"("y")", 1, {'y', 0});
    } else {
      if (written.contains(R"("a\0")")) check_row(0, R"("a\0")", 2, {'a', 0, 'b', 0});
      else check_row(0, R"("abc")", 1, {'a', 'b', 'c', 0});
      check_row(1, R"("de")", 1, {'d', 'e', 0});
    }
  }

  // N3096 §6.7.10. An unbraced subarray consumes only enough
  // clauses for its own elements. Explicit braces finish it early.
  for (const auto& [shape, written, expanded] : std::array{
           std::tuple{"[2][2]", "{{[0] = 1}}", "{{1}}"},
           std::tuple{"[2][2]", "{{[1] = {3}}}", "{{0, 3}}"},
           std::tuple{"[2][2]", "{[1] = {3}}", "{{}, {3}}"},
           std::tuple{"[2][2]", "{[1]=7,8}", "{{}, {7, 8}}"},
           std::tuple{"[2][2]", "{[1] = {2}}", "{{}, {2}}"},
           std::tuple{"[3][2]", "{[1] = {[1] = 4}, {6}}", "{{}, {0, 4}, {6}}"},
           std::tuple{"[2][2]", "{[0]={1,2}, [0]={3}}", "{{3}}"},
           // A braced replacement initializes the whole row. A scalar
           // replacement leaves any other initialized cells intact.
           std::tuple{"[2][2]", "{[0]={1,2}, [0]=3}", "{{3, 2}}"},
           std::tuple{"[2][2]", "{[1][0]=7}", "{{}, {7}}"},
           std::tuple{"[2][2]", "{[0][1]=7, [0]={3}}", "{{3}}"},
           std::tuple{"[2][3]", "{[0]={11,12,13}, [0][1]=22}", "{{11,22,13}}"},
           std::tuple{"[2][3]", "{[0][1]=2, 3, 4}", "{{0,2,3}, {4}}"},
           std::tuple{"[2][3]", "{[1][2]=9, [0][2]=4, 5}", "{{0,0,4}, {5,0,9}}"},
           std::tuple{"[2][2]", "{[0][1]=3, {4, 5}}", "{{0,3}, {4,5}}"},
           std::tuple{"[2][2][2]", "{[0][1][0]=3,4,5}", "{{{}, {3,4}}, {{5}}}"},
           std::tuple{"[2][2][2]", "{[1][0]={7,8}, [1][0][1]=6, 5}", "{{}, {{7,6}, {5}}}"},
           std::tuple{"[2][2][2]", "{[1] = {[0][1]=4, 5}}", "{{}, {{0,4}, {5}}}"},
           std::tuple{"[2][2]", "{[1]={6}, [0]={3}, {7}}", "{{3}, {7}}"},
           std::tuple{"[2][2]", "{11, [1] = {22}}", "{{11}, {22}}"},
           std::tuple{"[2][2][2]", "{[1] = {[1] = {[1] = 9}}}", "{{}, {{}, {0, 9}}}"},
           std::tuple{"[2][2][2]", "{1, [1] = {{4}, 5, 6}}", "{{{1}}, {{4}, {5, 6}}}"},
           std::tuple{"[2][2]", "{1, 2}", "{{1, 2}}"},
           std::tuple{"[2][3]", "{1, 2}", "{{1, 2}}"},
           std::tuple{"[2][2]", "{11, 12, 13,}", "{{11, 12}, {13}}"},
           std::tuple{"[2][2]", "{{11}, 12, 13}", "{{11}, {12, 13}}"},
           std::tuple{"[2][2]", "{11, 12, {13}}", "{{11, 12}, {13}}"},
           std::tuple{"[2][2][2]", "{1, 2, 3, 4, 5}", "{{{1, 2}, {3, 4}}, {{5}}}"},
           std::tuple{"[2][2][2]", "{1, 2, {3}, 4, 5, 6}", "{{{1, 2}, {3}}, {{4, 5}, {6}}}"}}) {
    const auto source = std::format(
        "static int reference{0} = {2}; int actual{0} = {1}; "
        "void f(void) {{ int a{0} = {1}; int b{0} = {2}; static int c{0} = {1}; }}",
        shape, written, expanded);
    const auto tokens = pp::preprocess(source, file);
    const auto result = analyze(tokens.region);
    check(tokens.diags.empty() && result && result->objects.size() == 2 && result->functions.size() == 1 &&
          result->functions.front().definition, source);
    if (!result || result->objects.size() != 2 || result->functions.size() != 1 ||
        !result->functions.front().definition) continue;
    const auto& fn = *result->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto& reference = result->objects[0].initializer;
    const auto& actual = result->objects[1].initializer;
    check(slots.size() == 3 && reference && actual && reference->value == actual->value &&
          in.ast.get<ast::StaticVar>(slots[2].decl).value == reference->value, source);
    if (slots.size() != 3) continue;
    const auto a = in.ast.get<ast::LocalVar>(slots[0].decl).init;
    const auto b = in.ast.get<ast::LocalVar>(slots[1].decl).init;
    // Source widths differ, but nested lists, typed zero tails and
    // written scalar values must have the same shape and order.
    // A skipped row has a single ValueInit. Its explicit counterpart
    // may spell out the aggregate or individual zero-valued leaves.
    const auto zero = [&](this auto&& self, ast::NodeId id) -> bool {
      if (in.ast.is<ast::ValueInit>(id)) return true;
      if (in.ast.is<ast::Literal>(id))
        return in.ast.get<ast::Literal>(id).value == ast::int_value(in, target, ast::Builtin::int_, 0);
      if (!in.ast.is<ast::InitList>(id)) return false;
      for (const auto child : in.ast.children(in.ast.get<ast::InitList>(id).elems))
        if (!self(child.id)) return false;
      return true;
    };
    const auto equivalent = [&](this auto&& self, ast::NodeId x, ast::NodeId y) -> bool {
      if (in.ast.is<ast::ValueInit>(x) && in.ast.is<ast::InitList>(y))
        return in.ast.get<ast::ValueInit>(x).info.type == in.ast.get<ast::InitList>(y).info.type && zero(y);
      if (in.ast.is<ast::ValueInit>(x) && in.ast.is<ast::Literal>(y))
        return in.ast.get<ast::ValueInit>(x).info.type == in.ast.get<ast::Literal>(y).info.type && zero(y);
      if (in.ast.is<ast::Literal>(x) && in.ast.is<ast::Literal>(y)) {
        const auto left = in.ast.get<ast::Literal>(x);
        const auto right = in.ast.get<ast::Literal>(y);
        return left.info.type == right.info.type && left.value == right.value;
      }
      if (in.ast.is<ast::ValueInit>(x) && in.ast.is<ast::ValueInit>(y))
        return in.ast.get<ast::ValueInit>(x).info.type == in.ast.get<ast::ValueInit>(y).info.type;
      if (!in.ast.is<ast::InitList>(x) || !in.ast.is<ast::InitList>(y)) return false;
      const auto lhs = in.ast.get<ast::InitList>(x);
      const auto rhs = in.ast.get<ast::InitList>(y);
      const auto left = in.ast.children(lhs.elems);
      const auto right = in.ast.children(rhs.elems);
      if (lhs.info.type != rhs.info.type || left.size() != right.size()) return false;
      for (unsigned i = 0; i < left.size(); ++i)
        if (!self(left[i].id, right[i].id)) return false;
      return true;
    };
    check(equivalent(a.id, b.id), source);
    if (std::string_view(written) == "{[0]={11,12,13}, [0][1]=22}") {
      const auto rows = in.ast.children(in.ast.get<ast::InitList>(a.id).elems);
      const auto start = source.find(written, source.find("int a["));
      check(rows.size() == 2 && in.ast.is<ast::ValueInit>(rows[1].id), source);
      if (rows.size() == 2) {
        const auto cells = in.ast.children(in.ast.get<ast::InitList>(rows[0].id).elems);
        const auto base = fn.begin + 1 + a.at + rows[0].at;
        constexpr std::array sites{"11", "22", "13"};
        check(cells.size() == sites.size(), source);
        for (unsigned i = 0; i < sites.size() && i < cells.size(); ++i)
          check(tokens.region.site(base + cells[i].at).offset == source.find(sites[i], start), source);
      }
    }
    if (std::string_view(written) == "{11, [1] = {22}}") {
      const auto rows = in.ast.children(in.ast.get<ast::InitList>(a.id).elems);
      const auto base = fn.begin + 1 + a.at;
      const auto start = source.find(written, source.find("int a["));
      check(rows.size() == 2, source);
      if (rows.size() == 2) {
        const auto first = in.ast.children(in.ast.get<ast::InitList>(rows[0].id).elems);
        const auto last = in.ast.children(in.ast.get<ast::InitList>(rows[1].id).elems);
        check(first.size() == 2 && last.size() == 2 && in.ast.is<ast::ValueInit>(first[1].id) &&
              in.ast.width(first[1].id) == 0 &&
              tokens.region.site(base + rows[0].at + first[1].at).offset == source.find(", [1]", start) &&
              tokens.region.site(base + rows[1].at).offset == source.find("{22", start) &&
              tokens.region.site(base + rows[1].at + last[0].at).offset == source.find("22", start), source);
      }
    }
    if (std::string_view(written) == "{11, 12, 13,}") {
      const auto rows = in.ast.children(in.ast.get<ast::InitList>(a.id).elems);
      const auto base = fn.begin + 1 + a.at;
      const auto start = source.find(written, source.find("int a["));
      check(rows.size() == 2 && tokens.region.site(base + rows[0].at).offset == start + 1 &&
            tokens.region.site(base + rows[1].at).offset == source.find("13", start), source);
      if (rows.size() == 2) {
        const auto cells = in.ast.children(in.ast.get<ast::InitList>(rows[1].id).elems);
        check(cells.size() == 2 && cells[0].at == 0 && in.ast.is<ast::ValueInit>(cells[1].id) &&
              in.ast.width(cells[1].id) == 0 &&
              tokens.region.site(base + rows[1].at + cells[1].at).offset == source.find('}', start), source);
      }
    }
  }

  constexpr std::string_view text =
      "int f(int i, int j) { int m[4][1+2] = {{11, 12}, {}, {31}, }; return m[i++][j++]; }";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->functions.size() == 1 && unit->functions.front().definition, text);
  if (unit && unit->functions.size() == 1 && unit->functions.front().definition) {
    const auto& fn = *unit->functions.front().definition;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto row = ast::array_of(in, target, integer, ast::int_value(in, target, target.size_type, 3));
    const auto matrix = ast::array_of(in, target, row, ast::int_value(in, target, target.size_type, 4));
    const auto slots = in.seqs.elements(fn.body.locals);
    check(slots.size() == 3 && slots[2].type == matrix, text);
    if (slots.size() == 3) {
      const auto init = in.ast.get<ast::LocalVar>(slots[2].decl).init;
      const auto list = in.ast.get<ast::InitList>(init.id);
      const auto rows = in.ast.children(list.elems);
      const auto base = fn.begin + 1 + init.at;
      check(list.info.type == matrix && rows.size() == 4 && input.region.site(base).offset == text.find("{{"), text);
      if (rows.size() == 4) {
        constexpr std::array markers{"{11", "{}", "{31"};
        constexpr std::array expected{11, 12, 0, 0, 0, 0, 31, 0, 0};
        for (unsigned i = 0; i < markers.size(); ++i) {
          const auto at = base + rows[i].at;
          const auto start = text.find(markers[i]);
          check(in.ast.is<ast::InitList>(rows[i].id), text);
          if (!in.ast.is<ast::InitList>(rows[i].id)) continue;
          const auto nested = in.ast.get<ast::InitList>(rows[i].id);
          const auto cells = in.ast.children(nested.elems);
          check(nested.info.type == row && cells.size() == 3 && input.region.site(at).offset == start, text);
          if (cells.size() != 3) continue;
          for (unsigned j = 0; j < cells.size(); ++j) {
            const auto value = expected[3 * i + j];
            const auto offset = input.region.site(at + cells[j].at).offset;
            if (value) {
              check(in.ast.get<ast::Literal>(cells[j].id).value == ast::int_value(in, target, integer, value) &&
                    offset == text.find(std::to_string(value), start), text);
            } else {
              check(in.ast.get<ast::ValueInit>(cells[j].id).info.type == integer &&
                    offset == text.find('}', start), "fill each row at its own closing brace");
            }
          }
        }
        check(in.ast.is<ast::ValueInit>(rows[3].id) && in.ast.get<ast::ValueInit>(rows[3].id).info.type == row &&
              input.region.site(base + rows[3].at).offset == text.find("};"), "the outer brace fills the last row");
      }
    }

    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    const auto read = in.ast.get<ast::ImplicitConversion>(returned_expression(in, fn));
    check(read.info.type == integer && read.conversion == ast::ConversionKind::lvalue_to_rvalue, text);
    const auto begin = fn.begin + stmts.back().at + 1;
    const auto subscript = [&](ast::NodeId id, ast::QualType element, unsigned slot, std::string_view marker) {
      const auto deref = in.ast.get<ast::Unary>(id);
      const auto add = in.ast.get<ast::Binary>(deref.operand.id);
      const auto decay = in.ast.get<ast::ImplicitConversion>(add.lhs.id);
      const auto step = in.ast.get<ast::Unary>(add.rhs.id);
      check(deref.op == ast::UnaryOp::deref && deref.info.type == element &&
            deref.info.category == ast::ValueCategory::lvalue && add.op == ast::BinaryOp::add &&
            add.info.type == ast::pointer_to(in, element) && decay.info.type == add.info.type &&
            decay.conversion == ast::ConversionKind::array_to_pointer && add.lhs.at == 0, text);
      check(step.op == ast::UnaryOp::post_inc && in.ast.get<ast::LocalRef>(step.operand.id).local == slot &&
            input.region.site(begin + deref.operand.at + add.rhs.at).offset == text.find(marker),
            "each index update is one operand of its own unsequenced pointer addition");
      return decay.operand.id;
    };
    const auto selected = subscript(read.operand.id, integer, 1, "j++");
    const auto object = subscript(selected, row, 0, "i++");
    check(in.ast.get<ast::LocalRef>(object).local == 2 && in.ast.width(selected) == 5, text);
  }

  // N3096 §§6.3.2.1, 6.7.3, 6.7.10. The initialized leaf values
  // are integers. Both array levels retain the qualified element type.
  constexpr std::string_view qualified =
      "int inspect(const int a[][3], const int *p, const void *whole); "
      "int f(void) { typedef int Cell; const Cell m[2][3] = {{11}, {23, 29}}; "
      "return inspect(m, m[1], &m); }";
  const auto source = pp::preprocess(qualified, file);
  const auto parsed = analyze(source.region);
  check(source.diags.empty() && parsed && parsed->functions.size() == 2 && parsed->functions.back().definition, qualified);
  if (parsed && parsed->functions.size() == 2 && parsed->functions.back().definition) {
    using K = ast::ConversionKind;
    const auto& fn = *parsed->functions.back().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto leaf = ast::with_cv(integer, ast::Cv::const_);
    const auto row = ast::array_of(in, target, leaf, ast::int_value(in, target, target.size_type, 3));
    const auto matrix = ast::array_of(in, target, row, ast::int_value(in, target, target.size_type, 2));
    check(slots.size() == 1 && slots.front().type == matrix, qualified);
    if (slots.size() == 1) {
      const auto init = in.ast.get<ast::LocalVar>(slots.front().decl).init;
      const auto list = in.ast.get<ast::InitList>(init.id);
      const auto rows = in.ast.children(list.elems);
      check(list.info.type == matrix && rows.size() == 2, qualified);
      if (rows.size() == 2) {
        const auto second = in.ast.get<ast::InitList>(rows[1].id);
        const auto cells = in.ast.children(second.elems);
        const auto start = fn.begin + in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts)[1].at +
                           init.at + rows[1].at;
        check(second.info.type == row && cells.size() == 3 &&
              in.ast.get<ast::Literal>(cells[1].id).value == ast::int_value(in, target, integer, 29) &&
              in.ast.get<ast::ValueInit>(cells[2].id).info.type == integer &&
              source.region.site(start + cells[1].at).offset == qualified.find("29"), qualified);
      }
    }
    const auto call = in.ast.get<ast::Call>(returned_expression(in, fn));
    const auto args = in.ast.children(call.args);
    check(call.function == parsed->functions.front().declaration.entity && args.size() == 3, qualified);
    if (args.size() == 3) {
      const auto outer = in.ast.get<ast::ImplicitConversion>(args[0].id);
      const auto inner = in.ast.get<ast::ImplicitConversion>(args[1].id);
      const auto erased = in.ast.get<ast::ImplicitConversion>(args[2].id);
      const auto address = in.ast.get<ast::Unary>(erased.operand.id);
      check(outer.conversion == K::array_to_pointer && outer.info.type == ast::pointer_to(in, row) &&
            inner.conversion == K::array_to_pointer && inner.info.type == ast::pointer_to(in, leaf) &&
            in.ast.get<ast::Unary>(inner.operand.id).info.type == row && erased.conversion == K::pointer &&
            erased.info.type == ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_, ast::Cv::const_)) &&
            address.op == ast::UnaryOp::address_of && address.info.type == ast::pointer_to(in, matrix), qualified);
    }
  }

  for (const auto& [expression, bytes] : std::array{
           std::pair{"sizeof m", 12}, std::pair{"sizeof m[1]", 6},
           std::pair{"sizeof *m", 6}, std::pair{"sizeof m[0][1]", 2}}) {
    const auto code = std::format("unsigned long f(void) {{ short m[2][3]; return {}; }}", expression);
    const auto tokens = pp::preprocess(code, file);
    const auto result = analyze(tokens.region);
    check(tokens.diags.empty() && result && result->functions.size() == 1 &&
          result->functions.front().definition, code);
    if (!result || result->functions.size() != 1 || !result->functions.front().definition) continue;
    const auto& fn = *result->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto value = returned_expression(in, fn);
    check(slots.size() == 1 && (slots.front().flags & ast::local_flag::indeterminate) &&
          in.ast.get<ast::LocalVar>(slots.front().decl).init.id == ast::NodeId::none &&
          in.ast.get<ast::Literal>(value).value == ast::int_value(in, target, target.size_type, bytes), code);
  }

  using enum c23::IntReturnBodyProblem;
  const auto reject = [&](std::string_view decl, std::string_view marker, c23::IntReturnBodyProblem reason) {
    const auto code = std::format("void f(void) {{ {} }}", decl);
    const auto tokens = pp::preprocess(code, file);
    const auto result = analyze(tokens.region);
    const auto* error = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
    check(tokens.diags.empty() && error && has_return_problem(*error, reason) && result.error().at.item == item &&
          tokens.region.site(result.error().at.offset).offset == code.rfind(marker), code);
  };
  std::string dimensions;
  for (unsigned i = 0; i < 32; ++i) dimensions += "[1]";
  for (const auto& decl : {std::string{"int m[64][64];"}, "int m" + dimensions + ";",
                           std::string{"const int m[2][3];"}, std::string{"const int m[64][64];"},
                           "const unsigned short m" + dimensions + ";",
                           std::string{"const bool m[2][1][2] = {{{2}}, {{0, 1}}}; bool b = m[1][0][1];"},
                           std::string{"int m[2][2][2] = {{{1, 2}, {}}, {{3}}}; m[1][1][0] = 4;"},
                           std::string{"int m[2][2] = {{{1}, {}}, {{2,}, 3}};"},
                           std::string{R"(int a[1][2] = {"ab"[0], 2};)"},
                           std::string{"int m[2][3] = {}; int *row = m[1]; *row = 4;"}}) {
    const auto tokens = pp::preprocess("void f(void) { " + decl + " }", file);
    check(tokens.diags.empty() && analyze(tokens.region), decl);
  }
  reject("int m" + dimensions + "[1];", "[1]", unsupported_local_declarator);
  reject("int m[65][64];", "64", unsupported_local_declarator);
  reject("int a[1], m[64][64];", "64", unsupported_local_declarator);
  reject("int m[][2] = {};", "};", unsupported_local_initializer);
  reject("int m[][0] = {{1}};", "0]", unsupported_local_declarator);
  constexpr std::string_view complete = "void f(void) { int m[][2] = {[2047]={1}}; }";
  const auto bound = pp::preprocess(complete, file);
  check(bound.diags.empty() && analyze(bound.region), complete);
  reject("int m[][2] = {[2048]={1}};", "2048", unsupported_local_declarator);
  reject("int m[][2] = {[2047]={1}, {7}};", "{7}", unsupported_local_declarator);
  reject("const int m" + dimensions + "[1];", "[1]", unsupported_local_declarator);
  reject("const int m[65][64];", "64", unsupported_local_declarator);
  reject("const int m[2][3] = {}; int *row = m[1];", "m[1]", unsupported_local_initializer);
  reject("const int m[2][3] = {}; void *p = &m;", "&m", unsupported_local_initializer);
  reject(R"(char names[2][2] = {"ok", "abc"};)", R"("abc")", unsupported_local_initializer);
  reject(R"(unsigned char names[1][2] = {{"a" "bc"}};)", R"("a")", unsupported_local_initializer);
  reject(R"(char names[1][4] = {{"ab", 7}};)", "7", unsupported_local_initializer);
  reject("int m[2][2] = {1, [3] = {2}};", "3]", array_designator_out_of_bounds);
  reject("int m[2][2] = {[0] = [1] = 7};", "[1]", unsupported_local_initializer);
  reject("int m[2][2] = {[0]=, [1]={2}};", ",", unsupported_local_initializer);
  reject("int m[2][2] = {[0][-1]=7};", "-1", negative_array_designator);
  reject("int m[2][2] = {[0][3]=7};", "3]", array_designator_out_of_bounds);
  reject("int m[2][2] = {[0][1][0]=7};", "[0]=7", expected_array_designator_equal);
  reject("int m[2][2] = {[0][1] 7};", "7", expected_array_designator_equal);
  reject("int m[2][2] = {[1][1]=7, 8};", "8", excess_local_array_initializer_elements);
  reject("int m[2][2] = {[0] = {[-1] = 2}};", "-1", negative_array_designator);
  // Original storage and overwritten scalar slots have separate
  // limits. All declarations in this body share the replacement limit.
  constexpr std::string_view repeated = "void f(void) { int a[1][4096] = {[0]={1}, [0]={2}}; }";
  const auto repeat = pp::preprocess(repeated, file);
  check(repeat.diags.empty() && analyze(repeat.region), repeated);
  constexpr std::string_view overlay =
      "void f(void) { int a[1][1][4096] = {[0][0][0]=1, [0][0][1]=2}; }";
  const auto nested_overlay = pp::preprocess(overlay, file);
  check(nested_overlay.diags.empty() && analyze(nested_overlay.region),
        "a single overlay charges the 4096 scalar slots once across both enclosing arrays");
  reject("int a[1][4096] = {[0]={1}, [0]={2}, [0]={3}};", "{3}", unsupported_local_initializer);
  reject("int a[1][2048] = {[0]={1}, [0]={2}, [0]={3}}; int b[1][2048] = {[0]={4}, [0]={5}};",
         "{5}", unsupported_local_initializer);
  reject("int m[2][2] = {[0][1]=missing, [0][1]=7};", "missing", unsupported_local_initializer);
  reject("int m[2][2] = {[0] = {missing}, [0] = {2}};", "missing", unsupported_local_initializer);
  reject("int m[2][2] = {[0] = {1, 2, 42}, [0] = {3}};", "42", excess_local_array_initializer_elements);
  reject("int m[2][2] = {{1}, 2, 3, 4};", "4}", excess_local_array_initializer_elements);
  reject("int m[2][2] = {1, 2, {3, 4, 5}};", "5}", excess_local_array_initializer_elements);
  reject("int m[2][1] = {{1, 2}};", "2}", excess_local_array_initializer_elements);
  reject("int m[1][2] = {{1}, {2}};", "{2}", excess_local_array_initializer_elements);
  reject("int m[1][1][2] = {{{1}, {2}}};", "{2}", excess_local_array_initializer_elements);
  reject("int m[2][3]; int *p = m;", "m;", unsupported_local_initializer);
}

// N3096 §§6.2.1, 6.5.3.4, 6.6 and 6.7.6.2. The bound sees the
// outer typedef. The initializer and following declarators see the array.
void computed_automatic_array_bounds() {
  constexpr auto file = "/c23-unit/computed-bounds.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view text =
      "typedef unsigned short Width; int f(void) {\n"
      "  const int Width[sizeof(Width) + 1] = { [sizeof(Width) / sizeof(int) - 1] = 17 },\n"
      "            copy[sizeof Width / sizeof Width[0]] = {[2] = 17};\n"
      "  const int chosen[0 ? 9 / 0 : 3ULL] = {[2] = 17};\n"
      "  const int direct[3] = {[2] = 17}; return direct[2];\n"
      "}";
  HeaderHost host;
  for (const auto* target : {&ast::x86_64_linux, &ast::wasm32_unknown}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = target;
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, *target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
    };
    const auto input = pp::preprocess(session, text, file);
    const auto tu = analyze(input.region);
    check(input.diags.empty() && tu && tu->functions.size() == 1 && tu->functions.front().definition, text);
    if (tu && tu->functions.size() == 1 && tu->functions.front().definition) {
      const auto slots = in.seqs.elements(tu->functions.front().definition->body.locals);
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      const auto bound = ast::int_value(in, *target, target->size_type, 3);
      const auto expected = ast::array_of(in, *target, ast::with_cv(integer, ast::Cv::const_), bound);
      check(slots.size() == 4 && slots.back().type == expected, text);
      for (const auto& slot : slots) {
        check(slot.type == slots.back().type && slot.type == expected, "all four bounds yield one canonical array type");
        const auto init = in.ast.get<ast::LocalVar>(slot.decl).init;
        check(in.ast.is<ast::InitList>(init.id), text);
        if (!in.ast.is<ast::InitList>(init.id)) continue;
        const auto list = in.ast.get<ast::InitList>(init.id);
        const auto elems = in.ast.children(list.elems);
        check(list.info.type == expected && elems.size() == 3 && in.ast.is<ast::ValueInit>(elems[0].id) &&
              in.ast.is<ast::ValueInit>(elems[1].id) && in.ast.is<ast::Literal>(elems[2].id) &&
              in.ast.get<ast::Literal>(elems[2].id).value == ast::int_value(in, *target, integer, 17),
              "computed and literal bounds preserve the same designated value and zero-filled prefix");
      }
    }

    constexpr std::string_view limit = "void f(void) { int a[1 << 11], b[sizeof a / sizeof(int)]; }";
    const auto full = pp::preprocess(session, limit, file);
    check(full.diags.empty() && analyze(full.region), limit);
    const auto reject = [&](std::string_view decl, std::string_view marker, std::string_view detail = {}) {
      const auto source = std::format("void f(int n) {{ {} }}", decl);
      const auto bad = pp::preprocess(session, source, file);
      const auto unit = analyze(bad.region);
      const auto* error = unit ? nullptr : std::get_if<c23::IntReturnBodyError>(&unit.error().failure);
      check(bad.diags.empty() && error &&
            has_return_problem(*error, c23::IntReturnBodyProblem::unsupported_local_declarator) &&
            error->detail.contains(detail) && unit.error().at.item == item && error->token == unit.error().at.offset &&
            bad.region.site(error->token).offset == source.rfind(marker), source);
    };
    reject("int a[3 - 3];", "3 -");
    reject("int a[1 - 2];", "1 -");
    reject("int a[4294967296ULL + 3];", "4294967296ULL");
    reject("int a[4096 / 2], b[2048 + 1];", "2048");
    reject("int a[1 ? 3 : n];", "n]");
    reject("int a[1 + (9 / 0)];", "9", "division by zero");
    reject("int a[0 ? 4 : 2147483647 + 1];", "2147483647", "signed integer overflow");
    reject("int a[1U << 32];", "1U", "shift count");
  }
}

// N3096 §§6.2.1, 6.3.2.1, 6.7.3, 6.7.8 and 6.7.10. A fixed alias
// supplies the whole array shape to each automatic declarator.
void automatic_array_aliases() {
  using enum c23::IntReturnBodyProblem;
  constexpr auto file = "/c23-unit/automatic-array-alias.c";
  constexpr ast::ItemId item{1};
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
  };
  constexpr std::string_view text =
      "typedef int Row[4]; int use(const int *); int f(void) {\n"
      "  Row scratch, data = { [1] = 17, 23 }; const Row table = {9};\n"
      "  { int Row = 0; Row++; } for (Row cursor = {1}; cursor[0]; ) break;\n"
      "  int direct[4] = {}; scratch[0] = data[1]; return use(table);\n"
      "}";
  const auto input = pp::preprocess(session, text, file);
  const auto tu = analyze(input.region);
  check(input.diags.empty() && tu && tu->standalone_aliases.size() == 1 && tu->objects.empty() &&
        tu->functions.size() == 2 && tu->functions.back().definition, text);
  if (tu && tu->standalone_aliases.size() == 1 && tu->functions.size() == 2 && tu->functions.back().definition) {
    const auto& fn = *tu->functions.back().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto element = ast::with_cv(integer, ast::Cv::const_);
    const auto row = in.canonical(tu->standalone_aliases.front().type);
    const auto table = ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, 4));
    check(slots.size() == 6 && slots[0].type == row && slots[1].type == row && slots[2].type == table &&
          slots[3].type == integer && slots[4].type == row && slots[5].type == row,
          "the restored alias in the for initializer has the same canonical type as the direct array");
    if (slots.size() == 6) {
      check((slots[0].flags & ast::local_flag::indeterminate) &&
            in.ast.get<ast::LocalVar>(slots[0].decl).init.id == ast::NodeId::none,
            "an uninitialized array receives storage without an implicit zero list");
      const auto init = in.ast.get<ast::LocalVar>(slots[1].decl).init;
      const auto list = in.ast.get<ast::InitList>(init.id);
      const auto values = in.ast.children(list.elems);
      check(list.info.type == row && values.size() == 4 && in.ast.is<ast::ValueInit>(values[0].id) &&
            in.ast.is<ast::Literal>(values[1].id) && in.ast.is<ast::Literal>(values[2].id) &&
            in.ast.get<ast::Literal>(values[1].id).value == ast::int_value(in, target, integer, 17) &&
            in.ast.get<ast::Literal>(values[2].id).value == ast::int_value(in, target, integer, 23) &&
            in.ast.is<ast::ValueInit>(values[3].id), "fill both the designated hole and the omitted tail");
      const auto call = in.ast.get<ast::Call>(returned_expression(in, fn));
      const auto args = in.ast.children(call.args);
      check(args.size() == 1 && in.ast.is<ast::ImplicitConversion>(args[0].id), text);
      if (args.size() == 1 && in.ast.is<ast::ImplicitConversion>(args[0].id)) {
        const auto decay = in.ast.get<ast::ImplicitConversion>(args[0].id);
        check(decay.conversion == ast::ConversionKind::array_to_pointer &&
              decay.info.type == ast::pointer_to(in, element) && in.ast.is<ast::LocalRef>(decay.operand.id) &&
              in.ast.get<ast::LocalRef>(decay.operand.id).local == 2, "decay preserves element qualification");
      }
    }
  }

  // N3096 §§6.2.1 and 6.7.8. Each alias becomes visible after its
  // declarator. An inner array typedef shadows the entire prior shape.
  constexpr std::string_view local =
      "typedef long Row[2]; unsigned long f(void) { "
      "typedef short Scalar, *P, Row[3], Copy[sizeof(Row) / sizeof(Scalar)]; "
      "typedef short Row[1+2]; Row a = {7}; Copy b; P p = a; "
      "{ typedef int Row[4]; Row inner; } Row after; return sizeof(Row); }";
  const auto tokens = pp::preprocess(session, local, file);
  const auto parsed = analyze(tokens.region);
  check(tokens.diags.empty() && parsed && parsed->objects.empty() && parsed->standalone_aliases.size() == 1 &&
        parsed->functions.size() == 1 && parsed->functions.front().definition, local);
  if (parsed && parsed->functions.size() == 1 && parsed->functions.front().definition) {
    const auto& fn = *parsed->functions.front().definition;
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    const auto locals = in.seqs.elements(fn.body.locals);
    const auto element = ast::builtin(in, ast::Builtin::short_);
    const auto row = ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, 3));
    const auto inner = ast::array_of(in, target, ast::builtin(in, ast::Builtin::int_),
                                     ast::int_value(in, target, target.size_type, 4));
    check(stmts.size() == 8 && fn.static_locals.empty() && locals.size() == 5 &&
          locals[0].type == row && locals[1].type == row && locals[2].type == ast::pointer_to(in, element) &&
          locals[3].type == inner && locals[4].type == row, local);
    for (unsigned i = 0; i < 2 && i < stmts.size(); ++i) {
      const auto id = stmts[i].id;
      check(in.ast.is<ast::DeclStmt>(id) && in.ast.children(in.ast.get<ast::DeclStmt>(id).decls).empty() &&
            in.ast.width(id) == (i ? 9u : 25u) && tokens.region.site(fn.begin + stmts[i].at).offset ==
                local.find(i ? "typedef short Row" : "typedef short Scalar"), local);
    }
    if (locals.size() == 5) {
      const auto init = in.ast.get<ast::LocalVar>(locals[0].decl).init;
      const auto list = in.ast.get<ast::InitList>(init.id);
      const auto cells = in.ast.children(list.elems);
      check(list.info.type == row && cells.size() == 3 &&
            in.ast.get<ast::ImplicitConversion>(cells[0].id).info.type == element &&
            in.ast.get<ast::ValueInit>(cells[2].id).info.type == element, local);
    }
    const auto result = returned_expression(in, fn);
    check(in.ast.get<ast::Literal>(result).value == ast::int_value(in, target, target.size_type, 6),
          "sizeof observes the restored block typedef");
  }
  // N3096 §§6.2.1, 6.7.3 and 6.7.8. Each spelling introduces a
  // name, but the complete array type and its bound survive the chain.
  constexpr std::string_view synonyms =
      "typedef int Row[2]; typedef Row Pair, *Ptr; typedef Pair Copy; typedef Copy Pair; "
      "typedef const Copy Frozen; typedef int Grid[2][3]; typedef const Grid Board; "
      "Pair a = {1,2}; extern Copy a; Frozen fixed = {1,2}; "
      "unsigned long size(void) { typedef Pair Local; typedef const Local Locked; "
      "static Locked stored = {1,2}; Local plain; "
      "{ typedef Board Pair; Pair inner = {{7}}; } Pair restored; return sizeof(Board); }";
  const auto chain = pp::preprocess(session, synonyms, file);
  const auto unit = analyze(chain.region);
  constexpr std::array names{"Row", "Pair", "Copy", "Frozen", "Grid", "Board"};
  check(chain.diags.empty() && unit && unit->standalone_aliases.size() == names.size() &&
        unit->objects.size() == 2 && unit->functions.size() == 1 && unit->functions[0].definition, synonyms);
  if (unit && unit->standalone_aliases.size() == names.size() && unit->objects.size() == 2 &&
      unit->functions.size() == 1 && unit->functions[0].definition) {
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto two = ast::int_value(in, target, target.size_type, 2);
    const auto three = ast::int_value(in, target, target.size_type, 3);
    const auto pair = ast::array_of(in, target, integer, two);
    const auto frozen = in.qualified(pair, ast::Cv::const_);
    const auto matrix = ast::array_of(in, target, ast::array_of(in, target, integer, three), two);
    const auto board = in.qualified(matrix, ast::Cv::const_);
    const std::array expected{pair, pair, pair, frozen, matrix, board};
    std::set<ast::EntityId> entities;
    for (unsigned i = 0; i < names.size(); ++i) {
      const auto& alias = unit->standalone_aliases[i];
      check(in.names.spelling(alias.name) == names[i] && entities.insert(alias.entity).second &&
            chain.region.site(alias.first_token).offset == synonyms.find(names[i]) &&
            in.types.is<ast::STypedef>(alias.type) && in.types.get<ast::STypedef>(alias.type).alias == alias.entity &&
            in.canonical(alias.type) == expected[i], names[i]);
    }
    const auto& a = unit->objects[0];
    const auto& fixed = unit->objects[1];
    check(a.type == pair && a.first_bound == a.first_token && a.initializer && fixed.type == frozen &&
          fixed.initializer && chain.region.site(a.first_token).offset == synonyms.find("a ="), synonyms);
    const auto& fn = *unit->functions[0].definition;
    const auto locals = in.seqs.elements(fn.body.locals);
    check(locals.size() == 4 && fn.static_locals.size() == 1 && locals[0].type == frozen &&
          locals[1].type == pair && locals[2].type == board && locals[3].type == pair &&
          fixed.initializer && in.ast.get<ast::StaticVar>(locals[0].decl).value == fixed.initializer->value, synonyms);
    const auto size = returned_expression(in, fn);
    check(in.ast.is<ast::Literal>(size) &&
          in.ast.get<ast::Literal>(size).value == ast::int_value(in, target, target.size_type, 24), synonyms);
  }

  // N3096 §§6.7.6.2, 6.7.8, 6.7.10. Written dimensions wrap
  // the complete row. Only the outermost extent can be inferred.
  constexpr std::string_view composed =
      "typedef int Row[2]; typedef Row Grid[1+2]; typedef int Grid[3][2]; "
      "typedef const Row Frozen[3]; Grid extra[4]; "
      "extern Row data[]; Row data[] = {{1},{2},{3}}; extern int data[3][2]; "
      "static const Row fixed[3] = {{1},{2},{3}}; "
      "unsigned long bytes(void) { extern Row data[3]; typedef Row Local[3]; "
      "Local a; Row b[] = {[2]={7}}; static const Row saved[] = {{1},{2},{3}}; "
      "typedef int Pair[2]; Pair c[4][3]; return sizeof c; }";
  const auto wrapped = pp::preprocess(session, composed, file);
  const auto composition = analyze(wrapped.region);
  check(wrapped.diags.empty() && composition && composition->standalone_aliases.size() == 3 &&
        composition->objects.size() == 3 && composition->functions.size() == 1 &&
        composition->functions.front().definition, composed);
  if (composition && composition->standalone_aliases.size() == 3 && composition->objects.size() == 3 &&
      composition->functions.size() == 1 && composition->functions.front().definition) {
    const auto array = [&](ast::QualType element, unsigned count) {
      return ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, count));
    };
    const auto row = array(ast::builtin(in, ast::Builtin::int_), 2);
    const auto matrix = array(row, 3);
    const auto frozen = in.qualified(matrix, ast::Cv::const_);
    const auto cube = array(matrix, 4);
    const auto& aliases = composition->standalone_aliases;
    check(in.canonical(aliases[0].type) == row && in.canonical(aliases[1].type) == matrix &&
          in.canonical(aliases[2].type) == frozen &&
          wrapped.region.site(aliases[1].first_token).offset == composed.find("Grid"), composed);
    const auto& extra = composition->objects[0];
    const auto& data = composition->objects[1];
    const auto& fixed = composition->objects[2];
    check(extra.type == cube && extra.first_bound == extra.first_token && extra.first_tentative == extra.first_token &&
          data.type == matrix && data.initializer && data.first_bound == data.initializer->definition_token &&
          wrapped.region.site(data.first_token).offset == composed.find("data[]") &&
          wrapped.region.site(*data.first_bound).offset == composed.find("data[] =") &&
          fixed.type == frozen && fixed.linkage == ast::Linkage::internal && fixed.initializer, composed);
    const auto& fn = *composition->functions.front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    check(slots.size() == 4 && fn.static_locals.size() == 1, composed);
    if (slots.size() == 4) {
      check(slots[0].type == matrix && slots[1].type == matrix && slots[2].type == frozen &&
            slots[3].type == cube && fixed.initializer &&
            in.ast.get<ast::StaticVar>(slots[2].decl).value == fixed.initializer->value, composed);
      const auto list = in.ast.get<ast::InitList>(in.ast.get<ast::LocalVar>(slots[1].decl).init.id);
      const auto children = in.ast.children(list.elems);
      check(list.info.type == matrix && children.size() == 3 &&
            in.ast.get<ast::InitList>(children[2].id).info.type == row, composed);
    }
    const auto size = returned_expression(in, fn);
    check(in.ast.is<ast::Literal>(size) &&
          in.ast.get<ast::Literal>(size).value == ast::int_value(in, target, target.size_type, 96), composed);
  }

  constexpr std::string_view full_rows =
      "typedef int Row[2]; void f(void) { Row a[2048]; static Row b[2049]; }";
  const auto budget = pp::preprocess(session, full_rows, file);
  check(budget.diags.empty() && analyze(budget.region), full_rows);

  constexpr std::string_view capacity =
      "void f(void) { typedef int Huge[4097], Half[2048]; Half a, b; }";
  const auto fits = pp::preprocess(session, capacity, file);
  check(fits.diags.empty() && analyze(fits.region), "only objects consume the automatic element budget");

  constexpr std::string_view limit = "typedef int Half[2048]; void f(void) { int first[2048]; Half second; }";
  const auto full = pp::preprocess(session, limit, file);
  check(full.diags.empty() && analyze(full.region), limit);
  const auto reject = [&](std::string_view source, std::string_view marker, c23::IntReturnBodyProblem expected) {
    const auto bad = pp::preprocess(session, source, file);
    const auto result = analyze(bad.region);
    const auto* error = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
    check(bad.diags.empty() && error && has_return_problem(*error, expected) && result.error().at.item == item &&
          bad.region.site(result.error().at.offset).offset == source.rfind(marker), source);
  };
  reject("typedef int Row[2]; void f(void) { typedef Row A; typedef const Row A; }", "A;", duplicate_local_name);
  reject("void f(void) { typedef int Row[2]; typedef const Row A; A a = {}; a[0] = 2; }",
         "[0]", unmodifiable_indexed_target);
  reject("typedef int Row[4097]; void f(void) { typedef Row Huge; Huge a; }", "a;", unsupported_local_declarator);
  reject("typedef int Row[2]; void f(int n) { typedef Row Extra[n]; }", "n]", unsupported_local_declarator);
  reject("void f(void) { typedef int *A[2], *A[3]; }", "A[3]", duplicate_local_name);
  reject("void f(void) { typedef int *A[2]; const A a = {}; a[0] = 0; }", "[0]", unmodifiable_indexed_target);
  reject("void f(int n) { typedef int *A[n]; }", "n]", unsupported_local_declarator);
  constexpr std::string_view grid_fit = "void f(void) { typedef int Grid[32][64]; Grid a, b; }";
  const auto grid = pp::preprocess(session, grid_fit, file);
  check(grid.diags.empty() && analyze(grid.region), grid_fit);
  reject("void f(void) { int x[1]; typedef int Grid[32][64]; Grid a, b; }", "b;", unsupported_local_declarator);
  reject("typedef int Grid[64][65]; void f(void) { Grid a; }", "a;", unsupported_local_declarator);
  reject("void f(void) { typedef int Grid[2][3]; typedef int Grid[3][2]; }", "Grid[3]", duplicate_local_name);
  reject("void f(void) { typedef int Grid[2][3]; Grid a[0]; }", "0]", unsupported_local_declarator);
  std::string grid_rank = "void f(void) { typedef int Grid";
  for (unsigned i = 0; i < 32; ++i) grid_rank += "[1]";
  const auto limit_grid = pp::preprocess(session, grid_rank + "; }", file);
  check(limit_grid.diags.empty() && analyze(limit_grid.region), grid_rank);
  reject(grid_rank + "[2]; }", "[2]", unsupported_local_declarator);
  reject(grid_rank + "; Grid a[2]; }", "[2]", unsupported_local_declarator);
  reject(grid_rank + "; typedef Grid Extra[2]; }", "[2]", unsupported_local_declarator);
  reject("void f(void) { typedef int Huge[4097]; Huge a; }", "a;", unsupported_local_declarator);
  reject("void f(void) { typedef int A[2], B[3 - 3]; }", "3 -", unsupported_local_declarator);
  reject("void f(int n) { typedef int A[n]; }", "n]", unsupported_local_declarator);
  reject("void f(void) { typedef int A[2], A[3]; }", "A[3]", duplicate_local_name);
  reject("void f(void) { typedef int A[2]; int A; }", "A;", duplicate_local_name);
  reject("void f(int A) { typedef int A[2]; }", "A[2]", duplicate_local_name);
  reject("typedef int Huge[4097]; void f(void) { Huge a; }", "a;", unsupported_local_declarator);
  reject("typedef int Half[2048]; void f(void) { int a[1]; Half b, c = {}; }", "c =", unsupported_local_declarator);
  reject("typedef int Row[2]; void f(void) { Row a[2049]; }", "2049", unsupported_local_declarator);
  reject("typedef int Row[2]; void f(void) { Row a[1] = {{1,2,3}}; }", "3}", excess_local_array_initializer_elements);
  reject("typedef int Row[2]; void f(void) { Row a = {1,2,3}; }", "3", excess_local_array_initializer_elements);
  reject("typedef int Row[2]; void f(void) { Row a = {[2]=3}; }", "2]", array_designator_out_of_bounds);
  reject("typedef int Row[2]; void f(void) { const Row a = {}; a[0] = 1; }", "[", unmodifiable_indexed_target);
}

// #3625, GCC 16.2 Common Attributes, mode(word). N3096 §§6.2.7, 6.7.8.
void file_scope_word_mode_typedefs() {
  constexpr ast::ItemId item{1};
  constexpr auto file = "/c23-unit/word-mode.c";
  constexpr std::string_view spellings =
      "#define WORD __word__\n"
      "typedef int Register __attribute__ ((__mode__ (WORD)));\n"
      "typedef unsigned int Mask __attribute__((mode(word)));\n"
      "typedef signed int Register __attribute__((mode(__word__)));\n"
      "typedef long Register; typedef unsigned long Mask;\n"
      "Register read(Mask); long read(unsigned long);\n"
      "struct Entry { Register value; Mask flags; };\n";
  ast::Interners in;
  const auto long_type = ast::builtin(in, ast::Builtin::long_);
  const auto unsigned_long_type = ast::builtin(in, ast::Builtin::unsigned_long);
  HeaderHost host;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const ast::Target& target, ast::Compatibility mode, std::string_view source) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    pp::Session session(host, config);
    const auto preprocessed = pp::preprocess(session, source, file);
    check(preprocessed.diags.empty(), "preprocess the GNU word-mode test as C23");
    return c23::analyze_translation_unit(in, target, mode, ast::seed(file), item, preprocessed.region, &arena);
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto word : {ast::Builtin::long_, ast::Builtin::unsigned_long}) {
      check((*target)[word].size == 8 && (*target)[word].align == 8 &&
            ast::integer_rank(*target, word) == ast::integer_rank(*target, ast::Builtin::long_) &&
            ast::integer_rank(*target, word) < ast::integer_rank(*target, ast::Builtin::long_long),
            "the native word ABI distinguishes long from equally wide long long");
    }
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      const auto parsed = analyze(*target, mode, spellings);
      check(parsed && parsed->functions.size() == 2 && parsed->objects.empty() && parsed->records.size() == 1 &&
            parsed->records.front().members.size() == 2,
            "use signed and unsigned word aliases in direct prototypes and ordinary record fields");
      if (!parsed || parsed->functions.size() != 2 || parsed->records.size() != 1 ||
          parsed->records.front().members.size() != 2) continue;
      const auto& first = parsed->functions.front();
      const auto signature = in.types.get<ast::TFunction>(in.canonical(first.declaration.type));
      const auto params = in.seqs.elements(signature.params);
      const auto& fields = parsed->records.front().members;
      check(first.declaration.type == parsed->functions.back().declaration.type && signature.ret == long_type &&
            params.size() == 1 && params[0] == unsigned_long_type &&
            in.canonical(fields[0].type) == long_type && in.canonical(fields[1].type) == unsigned_long_type,
            "normalize GNU word mode to builtin types with the ordinary long rank, ABI and signedness");
    }
  }

  using enum c23::TranslationUnitProblem;
  const auto reject = [&](const ast::Target& target, std::string_view source, ast::u32 token,
                          c23::TranslationUnitProblem expected, std::optional<ast::Loc> previous = {}) {
    const auto rejected = analyze(target, ast::Compatibility::spec, source);
    const auto* problem = rejected ? nullptr : std::get_if<c23::TranslationUnitProblem>(&rejected.error().failure);
    check(problem && *problem == expected && rejected.error().at == ast::Loc{item, token} &&
          rejected.error().previous == previous, source);
  };
  const auto& x86_linux = ast::x86_64_linux;
  reject(x86_linux, "typedef int Register __attribute__((mode()));", 8, invalid_gnu_typedef_mode_attribute);
  reject(x86_linux, "typedef int Register __attribute__((mode(word, word)));", 9, invalid_gnu_typedef_mode_attribute);
  reject(x86_linux, "typedef int Register __attribute__((mode(pointer)));", 8, unsupported_gnu_typedef_mode);
  reject(x86_linux, "typedef float Register __attribute__((mode(word)));", 6, unsupported_gnu_typedef_mode_base);
  reject(x86_linux, "typedef int Base; typedef Base Register __attribute__((mode(word)));", 10,
         unsupported_gnu_typedef_mode_base);
  reject(x86_linux, "typedef int Register __attribute__((mode(word), aligned(16)));", 10, unsupported_typedef_declarator);
  reject(x86_linux, "typedef int Register __attribute__((mode(word))); typedef int Register;", 15,
         conflicting_typedef_type, ast::Loc{item, 2});
  reject(x86_linux, "typedef int X, Y __attribute__((mode(word)));", 5, unsupported_typedef_declarator);
  reject(x86_linux, "typedef int X __attribute__((mode(word))), Y;", 12, unsupported_typedef_declarator);
  reject(x86_linux, "typedef int (X) __attribute__((mode(word)));", 8, unsupported_gnu_typedef_mode_base);
  reject(x86_linux, "typedef long long Register; typedef int Register __attribute__((mode(word)));", 7,
         conflicting_typedef_type, ast::Loc{item, 3});
  reject(ast::wasm64_unknown, "typedef int Register __attribute__((mode(word)));", 6,
         unsupported_gnu_typedef_mode_target);
  reject(ast::wasm32_wasip1, "typedef int Register __attribute__((mode(word)));", 6,
         unsupported_gnu_typedef_mode_target);
}

// #3803, GNU Alternate Keywords and N3096 §6.9/1.
void gnu_external_declaration_prefix() {
  constexpr ast::ItemId item{1};
  constexpr auto path = "/c23-unit/gnu-external-extension.c";
  // Independently authored declaration controls.
  constexpr std::string_view records_marked = R"c23(__extension__ typedef struct {
    long long east;
    long long north;
} sensor_delta;

__extension__ __extension__ struct packet_stamp {
    long long sequence;
    long long tick;
};

#define FILE_PREFIX __extension__
FILE_PREFIX extern long long import_sample(const char *label);
int after_records(void) { return 37; }
)c23";
  constexpr std::string_view records_unmarked = R"c23(typedef struct {
    long long east;
    long long north;
} sensor_delta;

struct packet_stamp {
    long long sequence;
    long long tick;
};


extern long long import_sample(const char *label);
int after_records(void) { return 37; }
)c23";
  constexpr std::string_view cursor_marked = R"c23(#define FILE_PREFIX __extension__
FILE_PREFIX typedef int sample_count;
__extension__ static_assert(1);
extern int consume_count(sample_count value);
int after_cursor(void) { return 41; }
)c23";
  constexpr std::string_view cursor_unmarked = R"c23(
typedef int sample_count;
static_assert(1);
extern int consume_count(sample_count value);
int after_cursor(void) { return 41; }
)c23";
  constexpr std::string_view assertion_marked = R"c23(__extension__ static_assert(0, "declared assertion remains active");
)c23";
  constexpr std::string_view assertion_unmarked = R"c23(static_assert(0, "declared assertion remains active");
)c23";
  constexpr std::string_view follower_marked = R"c23(__extension__ 87;
)c23";
  constexpr std::string_view follower_unmarked = R"c23(87;
)c23";
  constexpr std::string_view misplaced_type = R"c23(int __extension__ telemetry;
)c23";
  constexpr std::string_view misplaced_typedef = R"c23(typedef __extension__ int sample_alias;
)c23";
  constexpr std::string_view misplaced_macro = R"c23(#define FILE_PREFIX __extension__
typedef FILE_PREFIX int sample_alias;
)c23";
  constexpr std::string_view truncated_single = R"c23(extern int earlier_probe(void);
__extension__
)c23";
  constexpr std::string_view truncated_repeat = R"c23(#define FILE_PREFIX __extension__
extern int earlier_probe(void);
__extension__ FILE_PREFIX
)c23";
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      ast::Interners in;
      HeaderHost host;
      pp::Config config;
      config.standard = lex::SourceStandard::c23;
      config.compatibility = mode;
      config.target = target;
      pp::Session session(host, config);
      std::pmr::monotonic_buffer_resource arena;
      const auto analyze = [&](const pp::Region& region) {
        return c23::analyze_translation_unit(in, *target, mode, ast::seed(path), item, region, &arena);
      };
      const auto input = pp::preprocess(session, records_marked, path);
      const auto control = pp::preprocess(session, records_unmarked, path);
      const auto marked = analyze(input.region);
      const auto plain = analyze(control.region);
      const bool record_shapes = marked && plain && marked->records.size() == 2 && plain->records.size() == 2;
      check(input.diags.empty() && control.diags.empty() && record_shapes,
            "parse direct and repeated leading markers on both record shapes");
      if (record_shapes) {
        const auto integer = ast::builtin(in, ast::Builtin::long_long);
        for (const auto index : {0u, 1u}) {
          const auto& record = marked->records[index];
          const auto& original = plain->records[index];
          const auto layout_of = [&](const auto& entry) {
            const sema::Types types(in, *target);
            std::vector<ast::Placed> fields;
            for (const auto& field : entry.members) {
              const auto placed = types.fixed_scalar_placement(field.type);
              if (placed) fields.push_back(*placed);
            }
            const auto id = in.types.get<ast::TClass>(entry.type).entity;
            return ast::record_layout({}, fields, entry.union_, true, std::to_underlying(id));
          };
          const auto layout = layout_of(record);
          const auto control_layout = layout_of(original);
          check(record.type == original.type && !layout.overflow && !control_layout.overflow &&
                layout.size == 16 && layout.align == 8 && layout.offsets == std::vector<std::uint64_t>{0, 8} &&
                layout.size == control_layout.size && layout.align == control_layout.align &&
                layout.offsets == control_layout.offsets && record.members.size() == 2 &&
                std::ranges::equal(record.members, original.members, [&](const auto& a, const auto& b) {
                  return a.name == b.name && in.canonical(a.type) == integer &&
                         in.canonical(a.type) == in.canonical(b.type) &&
                         input.region.site(a.name_token).offset == records_marked.find(in.names.spelling(a.name));
                }), "preserve canonical field types, order, layout and the actual member tokens");
        }
        check(marked->records[0].alias != ast::EntityId::none &&
              input.region.site(marked->records[0].alias_token).offset == records_marked.find("sensor_delta") &&
              marked->records[1].declaration_token &&
              input.region.site(*marked->records[1].declaration_token).offset == records_marked.find("packet_stamp"),
              "preserve the alias and nominal tag anchors");
      }

      const bool function_shapes = marked && plain && marked->functions.size() == 2 && plain->functions.size() == 2;
      check(function_shapes, "parse a macro-prefixed prototype and keep the following definition");
      if (function_shapes) {
        const auto& prototype = marked->functions.front();
        const auto& later = marked->functions.back();
        check(prototype.declaration.type == plain->functions.front().declaration.type &&
              prototype.declaration.linkage == ast::Linkage::external && !prototype.definition &&
              input.region.tokens[prototype.begin].kind == lex::Tk::kw___extension__ &&
              input.region.locs[prototype.begin].offset == records_marked.rfind("__extension__") &&
              input.region.site(prototype.begin).offset == records_marked.rfind("FILE_PREFIX") &&
              input.region.tokens[prototype.end - 1].kind == lex::Tk::semi &&
              input.region.site(prototype.group.first.at.offset).offset == records_marked.find("import_sample") &&
              later.begin == prototype.end && in.names.spelling(later.name) == "after_records" && later.definition,
              "retain the marker spelling and expansion, declarator location and complete written function extent");
      }

      const auto cursor_input = pp::preprocess(session, cursor_marked, path);
      const auto plain_cursor_input = pp::preprocess(session, cursor_unmarked, path);
      const auto cursor = analyze(cursor_input.region);
      const auto plain_cursor = analyze(plain_cursor_input.region);
      const bool cursor_shapes = cursor && plain_cursor && cursor->static_assertions.size() == 1 &&
                                 cursor->functions.size() == 2 && plain_cursor->functions.size() == 2;
      check(cursor_input.diags.empty() && plain_cursor_input.diags.empty() && cursor_shapes,
            "start the marked typedef and static-assertion grammars at their underlying tokens");
      if (cursor_shapes) {
        const auto token = cursor->static_assertions.front().first;
        check(cursor_input.region.site(token).offset == cursor_marked.find("static_assert") &&
              cursor->functions.front().declaration.type == plain_cursor->functions.front().declaration.type &&
              cursor->functions.back().definition &&
              in.names.spelling(cursor->functions.back().name) == "after_cursor",
              "preserve assertion location, typedef use and the following definition");
      }

      // typeof remains deferred. The prefix must not intercept its diagnostic.
      constexpr std::string_view deferred = "typedef typeof(int) sample_count;";
      constexpr std::string_view prefixed = "__extension__ typedef typeof(int) sample_count;";
      const auto direct_input = pp::preprocess(session, deferred, path);
      const auto prefixed_input = pp::preprocess(session, prefixed, path);
      const auto direct_error = analyze(direct_input.region);
      const auto prefixed_error = analyze(prefixed_input.region);
      check(!direct_error && !prefixed_error &&
            c23::describe(direct_error.error().failure) == c23::describe(prefixed_error.error().failure) &&
            direct_input.region.site(direct_error.error().at.offset).offset == deferred.find("typeof") &&
            prefixed_input.region.site(prefixed_error.error().at.offset).offset == prefixed.find("typeof"),
            "the prefixed typedef reaches the same unsupported type specifier");

      const auto reject = [&](std::string_view source, std::string_view diagnostic, std::size_t spelling,
                              std::size_t invocation) {
        const auto bad_input = pp::preprocess(session, source, path);
        const auto result = analyze(bad_input.region);
        check(bad_input.diags.empty() && !result, source);
        if (result) return;
        const auto& error = result.error();
        check(error.at.item == item && error.at.offset < bad_input.region.locs.size(), "retain a valid C diagnostic token");
        if (error.at.offset >= bad_input.region.locs.size()) return;
        check(c23::describe(error.failure).contains(diagnostic) &&
              bad_input.region.locs[error.at.offset].offset == spelling &&
              bad_input.region.site(error.at.offset).offset == invocation && !error.previous,
              "diagnose the written token and preserve its macro expansion site");
      };
      const auto reject_direct = [&](std::string_view source, std::string_view diagnostic, std::string_view token) {
        const auto where = source.rfind(token);
        reject(source, diagnostic, where, where);
      };
      for (const auto source : {assertion_marked, assertion_unmarked})
        reject_direct(source, "static assertion failed", "0");
      for (const auto source : {follower_marked, follower_unmarked})
        reject_direct(source, "expected a supported C type specifier", "87");
      reject_direct(misplaced_type, "expected a C function name", "__extension__");
      reject_direct(misplaced_typedef, "expected a supported C type specifier", "__extension__");
      reject(misplaced_macro, "expected a supported C type specifier", misplaced_macro.find("__extension__"),
             misplaced_macro.rfind("FILE_PREFIX"));
      constexpr std::string_view truncated = "expected a C external declaration after '__extension__'";
      reject_direct(truncated_single, truncated, "__extension__");
      reject(truncated_repeat, truncated, truncated_repeat.find("__extension__"), truncated_repeat.rfind("FILE_PREFIX"));
    }
  }
}

// #3615. N3096 §§6.2.1, 6.2.3, 6.7/3, 6.7.8/3 and 7.16/4.
// Adapt f259df84f to the common standalone typedef publication path.
void file_scope_va_list_aliases() {
  constexpr ast::ItemId item{1};
  constexpr auto file = "/c23-unit/varargs-aliases.c";
  constexpr std::string_view declarations =
      "#define ABI_LIST __builtin_va_list\n"
      "typedef ABI_LIST Internal; typedef Internal Public;\n"
      "typedef Public Public; typedef __builtin_va_list Internal;\n";
  using enum c23::TranslationUnitProblem;
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    ast::Interners in;
    sema::World world(in, *target);
    const auto builtin = world.builtin_va_list();
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = target;
    HeaderHost host;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](std::string_view source, ast::Compatibility mode = ast::Compatibility::spec) {
      const auto preprocessed = pp::preprocess(session, source, file);
      check(preprocessed.diags.empty(), "preprocess the builtin va_list declaration fixture as C23");
      return c23::analyze_translation_unit(in, *target, mode, ast::seed(file), item, preprocessed.region,
          &arena, {}, false, {}, {}, {}, builtin);
    };
    const auto aliases = analyze(declarations);
    check(aliases && aliases->standalone_aliases.size() == 2 && aliases->objects.empty() &&
          aliases->functions.empty() && aliases->records.empty(),
          "bare builtin va_list chains and repeated aliases create only two source declarations");
    if (aliases && aliases->standalone_aliases.size() == 2) {
      const auto& direct = aliases->standalone_aliases[0];
      const auto& chain = aliases->standalone_aliases[1];
      const auto first = in.types.get<ast::STypedef>(direct.type);
      const auto second = in.types.get<ast::STypedef>(chain.type);
      check(first.alias != second.alias && first.type == builtin && second.type == direct.type &&
            in.canonical(chain.type) == builtin && direct.first_token == 2 && chain.first_token == 6,
            "retain the first alias tokens, two distinct identities and the chain's named type");
    }
    if (target == &ast::x86_64_linux) {
      const bool array_type = in.types.is<ast::TArray>(builtin);
      check(array_type, "SysV x86-64 builtin va_list is an array type");
      if (array_type) {
        const auto array = in.types.get<ast::TArray>(builtin);
        check(in.types.is<ast::TClass>(array.elem) && ast::int_bits(in, array.bound).lo == 1,
              "SysV x86-64 builtin va_list is an array of one shared ABI record");
      }
    } else if (target == &ast::aarch64_linux) {
      check(in.types.is<ast::TClass>(builtin), "AAPCS64 builtin va_list is the shared ABI record");
    } else {
      const bool pointer_type = in.types.is<ast::TPointer>(builtin);
      check(pointer_type, "Darwin arm64 builtin va_list is a pointer type");
      if (pointer_type)
        check(ast::builtin_of(in, in.types.get<ast::TPointer>(builtin).pointee) == ast::Builtin::char_,
              "Darwin arm64 builtin va_list points to plain char");
      // A compatible repeat can introduce the builtin origin through
      // an older, ordinary character-pointer name on Darwin.
      const std::string mixed = "typedef char *A; typedef __builtin_va_list B; typedef B A; typedef A C;";
      const auto repeated = analyze(mixed);
      if (repeated && repeated->standalone_aliases.size() == 3) {
        const auto& names = repeated->standalone_aliases;
        check(names[0].first_token == 3 && in.names.spelling(names[0].name) == "A" &&
              names[1].first_token == 7 && in.names.spelling(names[1].name) == "B" &&
              names[2].first_token == 15 && in.names.spelling(names[2].name) == "C" &&
              in.canonical(names[2].type) == builtin,
              "publish the first ordinary anchor when a compatible repeat discovers the ABI alias");
      } else {
        check(false, "the Darwin character pointer agrees with the builtin type");
      }
      for (const auto suffix : {" A object;", " C object;"}) {
        const auto storage = analyze(mixed + suffix);
        const auto* issue = storage ? nullptr : std::get_if<c23::TranslationUnitProblem>(&storage.error().failure);
        check(issue && *issue == unsupported_builtin_va_list_use && storage.error().at == ast::Loc{item, 17},
              "the compatible spelling and its synonym both retain the storage restriction");
      }
    }

    const auto shadowed = analyze("typedef int __builtin_va_list; "
                                  "typedef __builtin_va_list Count; Count current(Count);");
    const auto int_type = ast::builtin(in, ast::Builtin::int_);
    check(shadowed && shadowed->standalone_aliases.empty() && shadowed->functions.size() == 1 &&
          in.types.get<ast::TFunction>(in.canonical(shadowed->functions.front().declaration.type)).ret == int_type,
          "a visible ordinary typedef hides the target builtin spelling");
    const auto shadowed_by_object = analyze("extern int __builtin_va_list; typedef __builtin_va_list Count;");
    check(!shadowed_by_object && shadowed_by_object.error().at.offset == 5 &&
          std::get_if<c23::TranslationUnitProblem>(&shadowed_by_object.error().failure) &&
          std::get<c23::TranslationUnitProblem>(shadowed_by_object.error().failure) == missing_type_specifier,
          "a visible non-type name also prevents implicit builtin lookup");

    constexpr std::array outside_scope{
        "typedef __builtin_va_list List; List value;",
        "typedef __builtin_va_list List; typedef List *Derived;",
        "typedef __builtin_va_list List; typedef List const Qualified;",
        "typedef __builtin_va_list List; typedef List Rows[2];",
        "typedef __builtin_va_list List; typedef List Reader(void);"};
    for (const auto* source : outside_scope) {
      const auto rejected = analyze(source);
      const auto* problem = rejected ? nullptr : std::get_if<c23::TranslationUnitProblem>(&rejected.error().failure);
      check(problem && *problem == unsupported_builtin_va_list_use,
            "defer builtin va_list storage and qualified or derived aliases on every target");
    }
    for (const auto suffix : {"struct Holder { List member; };", "int f(void) { return sizeof(List); }",
                              "int f(void) { List local; return 0; }"}) {
      const auto text = std::format("typedef __builtin_va_list Hidden; typedef Hidden List; {}", suffix);
      check(!analyze(text), text);
    }
    // #3777 and #3863, N3096 §§6.2.1, 6.7.6.3, 6.7.8 and 7.16/4.
    // Adapt f111f0094 to both target forms before any call ABI lowering.
    if (target == &ast::aarch64_linux || (target == &ast::x86_64_linux && in.types.is<ast::TArray>(builtin))) {
      const auto adjusted = target == &ast::aarch64_linux
          ? builtin : ast::pointer_to(in, in.types.get<ast::TArray>(builtin).elem);
      constexpr std::string_view prototypes =
          "typedef __builtin_va_list Direct; typedef Direct Chain;\n"
          "int collect(int channel, const char *format, Chain payload);\n"
          "int collect(int, const char *, Direct);";
      for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
        const auto parsed = analyze(prototypes, mode);
        check(parsed && parsed->functions.size() == 2 && parsed->standalone_aliases.size() == 2,
              "a bare va_list alias and its chain can name compatible parameters");
        if (!parsed || parsed->functions.size() != 2 || parsed->standalone_aliases.size() != 2) continue;
        const auto& first = parsed->functions[0];
        const auto& second = parsed->functions[1];
        check(first.declaration.entity == second.declaration.entity &&
              first.declaration.type == second.declaration.type && !first.definition && !second.definition,
              "both declarations share one C entity and signature");
        for (const auto* function : {&first, &second}) {
          const auto signature = in.types.get<ast::TFunction>(in.canonical(function->declaration.type));
          const auto parameters = in.seqs.elements(signature.params);
          const auto semantic = in.seqs.elements(function->declaration.params);
          const auto& written = function->written_parameters;
          check(parameters.size() == 3 && semantic.size() == 3 && written.size() == 3 &&
                signature.linkage == ast::LangLinkage::c, "keep the adjusted parameter in its written slot");
          if (parameters.size() != 3 || semantic.size() != 3 || written.size() != 3) continue;
          const bool named = function == &first;
          check(parameters[2] == adjusted && in.canonical(semantic[2].type) == adjusted &&
                in.canonical(written[2].object_type) == adjusted &&
                written[2].written_va_list == parsed->standalone_aliases[named ? 1 : 0].type &&
                written[2].begin == (named ? 19u : 32u) && written[2].end == (named ? 21u : 33u) &&
                written[2].name == (named ? std::optional{ast::u32{20}} : std::nullopt),
                "adjust only array representations and retain each written typedef and name");
        }
      }

      using enum c23::PrototypeProblem;
      const auto reject_parameter = [&](std::string_view source, c23::PrototypeProblem reason, ast::u32 token,
                                        std::optional<ast::u32> prior = std::nullopt) {
        const auto rejected = analyze(source);
        const auto* error = rejected ? nullptr : std::get_if<c23::PrototypeError>(&rejected.error().failure);
        check(error && error->problem == reason && rejected.error().at == ast::Loc{item, token} &&
              error->prior_token == prior, source);
      };
      reject_parameter("typedef __builtin_va_list List; int collect(List *payload);",
                       unsupported_va_list_parameter, 8);
      reject_parameter("typedef __builtin_va_list List; int collect(const List payload);",
                       unsupported_va_list_parameter, 7);
      reject_parameter("typedef __builtin_va_list List; int collect(List const payload);",
                       unsupported_va_list_parameter, 8);
      reject_parameter("typedef __builtin_va_list List; int collect(List payload[]);",
                       unsupported_va_list_parameter, 9);
      reject_parameter("typedef __builtin_va_list List; int collect(List payload, ...);",
                       unsupported_va_list_parameter, 7);
      reject_parameter("typedef __builtin_va_list List; int collect(List payload) { return 0; }",
                       unsupported_va_list_parameter, 7);
      reject_parameter("typedef __builtin_va_list List; int collect(List payload) "
                       "__attribute__((nothrow)) { return 0; }",
                       unsupported_va_list_parameter, 7);
      reject_parameter("typedef __builtin_va_list List; int apply(int (*handler)(List));",
                       unsupported_va_list_parameter, 13);
      reject_parameter("typedef __builtin_va_list List; int collect(int List, List hidden);",
                       unsupported_parameter_type, 10);
      reject_parameter("typedef __builtin_va_list List; int collect(List payload, List payload);",
                       repeated_parameter_name, 11, 8);
      reject_parameter("typedef __builtin_va_list List; typedef int Handler(List);",
                       unsupported_va_list_parameter, 8);
      reject_parameter("typedef __builtin_va_list List; typedef int (*Handler)(List);",
                       unsupported_va_list_parameter, 11);
      // A declaration does not admit a call even when zero could convert
      // to the adjusted pointer on AMD64.
      const auto call = analyze("typedef __builtin_va_list List; int collect(List); "
                                "int invoke(void) { return collect(0); }");
      const auto* failure = call ? nullptr : std::get_if<c23::IntReturnBodyError>(&call.error().failure);
      check(failure && has_return_problem(*failure, c23::DirectIntCallProblem::unsupported_prototype) &&
            call.error().at == ast::Loc{item, 17}, "va_list parameters remain declaration-only");
      const auto mismatch = analyze("typedef __builtin_va_list List; "
                                    "int collect(List payload); int collect(int payload);");
      const auto* error = mismatch ? nullptr : std::get_if<c23::FunctionDeclarationError>(&mismatch.error().failure);
      check(error && error->problem == c23::FunctionDeclarationProblem::incompatible_type &&
            mismatch.error().at == ast::Loc{item, 12} && mismatch.error().previous == ast::Loc{item, 5},
            "an incompatible redeclaration reaches the signature check and locates both names");
    } else {
      for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
        const auto prototype = analyze("typedef __builtin_va_list List; int consume(List source);", mode);
        const auto* issue = prototype ? nullptr : std::get_if<c23::PrototypeError>(&prototype.error().failure);
        check(issue && issue->problem == c23::PrototypeProblem::unsupported_parameter_type &&
              prototype.error().at == ast::Loc{item, 7},
              "the Darwin character pointer representation does not open the Linux parameter path");
      }
    }
    const auto conflicting = analyze("typedef __builtin_va_list List; typedef int List;");
    const auto* problem = conflicting ? nullptr : std::get_if<c23::TranslationUnitProblem>(&conflicting.error().failure);
    check(problem && *problem == conflicting_typedef_type && conflicting.error().at.offset == 6 &&
          conflicting.error().previous == ast::Loc{item, 2},
          "conflicting typedefs keep the new alias name and its first declaration site");
  }
}

// #3815. N3096 §§6.7/3, 6.7.6.3 and 6.7.8. Adapt 151ce1e25 and
// fab1573b0 to the common typedef and prototype adjustment paths.
void file_scope_function_type_typedefs() {
  using enum c23::TranslationUnitProblem;
  constexpr ast::ItemId item{1};
  constexpr auto file = "/c23-unit/function-type-typedef.c";
  constexpr std::string_view declarations =
      "typedef long Read(void *context, char values[3], unsigned long count);\n"
      "typedef long Read(void *const state, char *values, const unsigned long count);\n"
      "typedef Read Reader;\n"
      "typedef long Reader(void *, char *, unsigned long);\n"
      "typedef char const *Render(int);\n"
      "typedef int Finish();\n"
      "typedef int Finish(void);\n"
      "typedef int (*PointerControl)(void);\n";
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    ast::Interners in;
    HeaderHost host;
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &ast::x86_64_linux;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, *config.target, mode, ast::seed(file), item, region, &arena);
    };
    const auto input = pp::preprocess(session, declarations, file);
    const auto result = analyze(input.region);
    check(input.diags.empty() && result && result->functions.empty() && result->objects.empty() &&
          result->records.empty(), "function typedefs reconcile adjusted parameter types without defining entities");

    if (result && result->standalone_aliases.size() == 4) {
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      const auto opaque = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
      const auto bytes = ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_));
      const auto immutable = ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_, ast::Cv::const_));
      const auto count = ast::builtin(in, ast::Builtin::unsigned_long);
      const auto read = ast::function_type(in, ast::builtin(in, ast::Builtin::long_),
                                           std::array{opaque, bytes, count}, {.linkage = ast::LangLinkage::c});
      const auto render = ast::function_type(in, immutable, std::array{integer}, {.linkage = ast::LangLinkage::c});
      const auto finish = ast::function_type(in, integer, {}, {.linkage = ast::LangLinkage::c});
      const auto& aliases = result->standalone_aliases;
      constexpr std::array names{"Read", "Reader", "Render", "Finish"};
      const std::array signatures{read, read, render, finish};
      for (std::size_t i = 0; i < names.size(); ++i) {
        const auto& alias = aliases[i];
        check(in.names.spelling(alias.name) == names[i] && in.types.is<ast::STypedef>(alias.type) &&
              in.types.get<ast::STypedef>(alias.type).alias == alias.entity &&
              in.canonical(alias.type) == signatures[i] &&
              input.region.site(alias.first_token).offset == declarations.find(names[i]),
              "each direct function alias retains its first site and canonical C function type");
      }
      check(aliases[0].entity != aliases[1].entity &&
            in.types.is<ast::STypedef>(aliases[1].type) &&
            in.types.get<ast::STypedef>(aliases[1].type).type == aliases[0].type,
            "the synonym is a distinct binding to the original written function alias");
    } else {
      check(false, "publish one standalone alias for each distinct function typedef name");
    }

    const auto reject = [&](std::string_view spelling, c23::TranslationUnitProblem problem) {
      const auto input = pp::preprocess(session, spelling, file);
      const auto result = analyze(input.region);
      const auto* error = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
      check(input.diags.empty() && error && *error == problem && result.error().at.item == item &&
            input.region.site(result.error().at.offset).offset == spelling.rfind("Handler") &&
            result.error().previous && result.error().previous->item == item &&
            input.region.site(result.error().previous->offset).offset == spelling.find("Handler"), spelling);
    };
    reject("typedef long Handler(int); typedef int Handler(int);", conflicting_typedef_type);
    reject("typedef int Handler(const char *); typedef int Handler(char *);", conflicting_typedef_type);
    reject("typedef int Handler(); typedef int Handler(int);", conflicting_typedef_type);
    reject("typedef int Handler(int); typedef int (*Handler)(int);", conflicting_typedef_type);
    reject("int Handler(void); typedef int Handler(void);", ordinary_name_conflict);
    reject("typedef int Handler(void); int Handler(void);", ordinary_name_conflict);
    reject("int Handler; typedef int Handler(void);", object_name_conflict);
    reject("typedef int Handler(void); int Handler;", object_name_conflict);

    const auto reject_bound = [&](std::string_view spelling, c23::PrototypeProblem problem,
                                  std::string_view token) {
      const auto input = pp::preprocess(session, spelling, file);
      const auto result = analyze(input.region);
      const auto* error = result ? nullptr : std::get_if<c23::PrototypeError>(&result.error().failure);
      check(input.diags.empty() && error && error->problem == problem &&
            input.region.site(result.error().at.offset).offset == spelling.find(token), spelling);
    };
    using BoundProblem = c23::PrototypeProblem;
    // Fixed array adjustment now also applies to the pointer typedef and definition controls.
    for (const auto spelling : {"typedef int (*PointerControl)(char[3]);",
                                "int read_fixed(char values[3]) { return 0; }",
                                "typedef int Scan(int n, char values[n]); typedef int Scan(int, char *);"}) {
      const auto control = pp::preprocess(session, spelling, file);
      check(control.diags.empty() && analyze(control.region).has_value(), spelling);
    }
    reject_bound("int install(int (*callback)(char[3]));", BoundProblem::unsupported_parameter_declarator, "[");
    reject_bound("typedef int Invalid(char[0]);", BoundProblem::invalid_array_bound, "0");
    reject_bound("typedef int Invalid(int n, char bytes[missing]);",
                 BoundProblem::unknown_array_bound_parameter, "missing");
    for (const std::string_view deferred : {
             "typedef int Handler(void) { return 0; }",
             "typedef int Handler(void); typedef Handler *Pointer;",
             "typedef int Handler(void); int install(Handler callback);",
             "typedef int Handler(void); Handler run;",
             "typedef int Handler(void); int run(void) { return sizeof(Handler); }",
         }) {
      const auto input = pp::preprocess(session, deferred, file);
      check(input.diags.empty() && !analyze(input.region), deferred);
    }
  }
}

// #3826, N3096 §§6.7.2.1/3, 6.7.6.1 and 6.7.8/3.
// Adapt 611a47a6c and 9551bc2f7 to the shared record representation.
void file_scope_function_pointer_members() {
  using enum c23::TranslationUnitProblem;
  constexpr ast::ItemId item{1};
  constexpr auto file = "/c23-unit/function-pointer-members.c";
  constexpr std::string_view source =
      "typedef int Read(const char *, unsigned long);\n"
      "typedef long Write(void *, char *, unsigned long);\n"
      "typedef Read Reader;\n"
      "struct Endpoints {\n"
      "  Reader *const receive;\n"
      "  Write *volatile transmit;\n"
      "  Read *volatile const retry;\n"
      "};\n";
  HeaderHost host;
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      ast::Interners in;
      pp::Config config;
      config.standard = lex::SourceStandard::c23;
      config.compatibility = mode;
      config.target = target;
      pp::Session session(host, config);
      std::pmr::monotonic_buffer_resource arena;
      const auto analyze = [&](const pp::Region& region) {
        return c23::analyze_translation_unit(in, *target, mode, ast::seed(file), item, region, &arena);
      };
      const auto input = pp::preprocess(session, source, file);
      const auto parsed = analyze(input.region);
      if (input.diags.empty() && parsed && parsed->records.size() == 1 && parsed->objects.empty() &&
          parsed->functions.empty() && parsed->records.front().members.size() == 3 &&
          parsed->function_member_typedefs.size() == 3) {
        const auto& record = parsed->records.front();
        const auto count = ast::builtin(in, ast::Builtin::unsigned_long);
        const auto read = ast::function_type(in, ast::builtin(in, ast::Builtin::int_),
            std::array{ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_, ast::Cv::const_)), count},
            {.linkage = ast::LangLinkage::c});
        const auto write = ast::function_type(in, ast::builtin(in, ast::Builtin::long_),
            std::array{ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_)),
                       ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_)), count},
            {.linkage = ast::LangLinkage::c});
        constexpr std::array names{"receive", "transmit", "retry"};
        constexpr std::array qualifiers{ast::Cv::const_, ast::Cv::volatile_, ast::Cv::const_volatile};
        for (std::size_t index = 0; index < names.size(); ++index) {
          const auto& member = record.members[index];
          const auto& use = parsed->function_member_typedefs[index];
          constexpr std::array uses{"Reader *", "Write *", "Read *"};
          constexpr std::array declarations{"Reader;", "Write(", "Read("};
          check(input.region.site(use.use_token).offset == source.find(uses[index]) &&
                input.region.site(use.declaration_token).offset == source.find(declarations[index]),
                "each written pointee refers to its own typedef declaration");
          check(in.names.spelling(member.name) == names[index] &&
                input.region.site(member.name_token).offset == source.find(names[index]) &&
                in.same_type(member.type, ast::with_cv(ast::pointer_to(in, index == 1 ? write : read), qualifiers[index])) &&
                in.types.is<ast::TPointer>(member.type) &&
                in.types.is<ast::STypedef>(in.types.get<ast::TPointer>(member.type).pointee),
                "preserve the written typedef, member site and exact C function signature under pointer CV");
        }
        check(in.types.is<ast::TPointer>(record.members[0].type) &&
              in.types.is<ast::TPointer>(record.members[2].type) &&
              in.types.get<ast::TPointer>(record.members[0].type).pointee !=
              in.types.get<ast::TPointer>(record.members[2].type).pointee,
              "a typedef synonym has its own written identity and shares its canonical signature");
      } else {
        check(false, "a direct function alias derives ordinary pointer fields with separate CV");
      }
      const auto reject = [&](std::string_view text, std::string_view marker, c23::TranslationUnitProblem problem,
                              bool prior = false) {
        const auto tokens = pp::preprocess(session, text, file);
        const auto bad = analyze(tokens.region);
        const auto* issue = bad ? nullptr : std::get_if<c23::TranslationUnitProblem>(&bad.error().failure);
        check(tokens.diags.empty() && issue && *issue == problem && bad.error().at.item == item &&
              tokens.region.site(bad.error().at.offset).offset == text.rfind(marker) &&
              (!prior || (bad.error().previous && bad.error().previous->item == item &&
                          tokens.region.site(bad.error().previous->offset).offset == text.find("Callback"))), text);
      };
      reject("typedef int Callback(void); struct Table { Callback select; };", "select", function_member_type, true);
      reject("typedef int Callback(void); struct Table { Callback *const restrict select; };",
             "restrict", restricted_function_pointer);
      reject("typedef int Callback(void); struct Table { Callback *select[2]; };", "[", unsupported_member_declarator);
      reject("typedef int Callback(void); struct Table { Callback **select; };", "**", unsupported_member_declarator);
      reject("typedef int Callback(void); union Table { Callback *select; };", "Callback", unsupported_record_member);
      reject("typedef int Callback(void); struct Table { const Callback *select; };", "const", unsupported_record_member);
      reject("typedef int Callback(void); struct Table { Callback (*select); };", "Callback", unsupported_record_member);
    }
  }
}

// N3096 §§6.2.1/4, 6.7.3/2, 6.7.6.1, 6.7.6.3 and 6.7.8 (#3590).
// Adapt the grouped typedef checks from 254b57eab and 48c262a58.
void function_pointer_typedefs() {
  constexpr auto file = "/c23-unit/function-pointer-typedefs.c";
  constexpr ast::ItemId item{1};
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &ast::x86_64_linux;
  pp::Session session(host, config);
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region, ast::Compatibility mode = ast::Compatibility::spec) {
    return c23::analyze_translation_unit(in, *config.target, mode, ast::seed(file), item, region, &arena);
  };
  constexpr std::string_view text =
      "typedef unsigned long Size; typedef int Row[3];\n"
      "typedef void *(*Allocate)(void *context, Size count, Size width);\n"
      "typedef void *(*Allocate)(void *, unsigned long, unsigned long);\n"
      "typedef const char *(*const volatile Render)(int Size);\n"
      "typedef char const *(*volatile const Render)(signed int);\n"
      "typedef int (*Process)(int n, const int values[n]);\n"
      "typedef int (*Process)(int, const int []);\n"
      "typedef int (*Process)(int, const int [3]);\n"
      "typedef int (*Process)(int, const Row);\n"
      "typedef int (*Process)(int, const int *);\n"
      "typedef void (*Release)(void *);\n"
      "int inspect(Allocate allocator, Render render, Process process, Release release);\n"
      "int inspect(Allocate, Render, Process, Release); Size last_size(void);\n";
  const auto input = pp::preprocess(session, text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->functions.size() == 3, text);
  if (unit && unit->functions.size() == 3) {
    const auto& callback = unit->functions.front();
    const auto fn = in.types.get<ast::TFunction>(in.canonical(callback.declaration.type));
    const auto args = in.seqs.elements(fn.params);
    const auto written = in.seqs.elements(callback.declaration.params);
    const ast::Loc first{item, callback.begin + 1};
    const ast::Loc second{item, unit->functions[1].begin + 1};
    check(input.region.site(first.offset).offset == text.find("inspect") &&
          input.region.site(second.offset).offset == text.rfind("inspect") &&
          advances_prototype(callback.group, unit->functions[1].group, first, second) &&
          in.types.get<ast::TFunction>(in.canonical(unit->functions[2].declaration.type)).ret ==
              ast::builtin(in, ast::Builtin::unsigned_long),
          "callback declarations coalesce and a prototype parameter leaves the outer Size typedef visible");
    if (args.size() == 4 && written.size() == args.size() && std::ranges::all_of(args, [&](auto type) {
          return ast::is_pointer(in, type) && ast::is_function(in, ast::pointee_of(in, type));
        })) {
      const auto signature = [&](unsigned index) {
        return in.types.get<ast::TFunction>(ast::pointee_of(in, args[index]));
      };
      const auto alloc = signature(0);
      const auto render = signature(1);
      const auto process = signature(2);
      const auto release = signature(3);
      const auto values = in.seqs.elements(process.params);
      const auto opaque = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
      const auto size = ast::builtin(in, ast::Builtin::unsigned_long);
      check(alloc.linkage == ast::LangLinkage::c && alloc.ret == opaque &&
            std::ranges::equal(in.seqs.elements(alloc.params), std::array{opaque, size, size}) &&
            ast::cv_of(args[1]) == ast::Cv::none &&
            ast::cv_of(in.canonical(written[1].type)) == ast::Cv::const_volatile &&
            render.ret == ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_, ast::Cv::const_)) &&
            values.size() == 2 &&
            values[1] == ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_, ast::Cv::const_)) &&
            ast::is_void(in, release.ret),
            "separate grouped-star CV, return pointee CV, array adjustment and C function linkage");
    } else {
      check(false, "the four adjusted parameters are function pointers");
    }
  }
  // The first Row hides the typedef through the end of this prototype.
  // sizeof(int)-1 gives 3, while sizeof(the array typedef)-1 would give 11.
  constexpr std::string_view rows =
      "typedef int Row[3]; typedef int (*Visit)(int Row, const int values[][sizeof(Row)-1]); "
      "typedef int (*Visit)(int, const Row *); int accept(Visit);";
  const auto matrix = pp::preprocess(session, rows, file);
  check(matrix.diags.empty() && analyze(matrix.region).has_value(), rows);

  constexpr std::string_view null_callback =
      "typedef int (*F)(int); int receive(F); int f(void) { return receive(0); }";
  const auto call = pp::preprocess(session, null_callback, file);
  check(call.diags.empty() && analyze(call.region).has_value(), null_callback);

  // N3096 §§6.2.1, 6.5.2.1, 6.5.3.4, 6.5.6 and 6.5.8.
  // Unevaluated operands still require valid types. The earlier parameter
  // must also hide the ordinary object of the same name in file scope.
  for (const auto& [parameter, operand] : std::array{
           std::pair{"F cb", "cb + 1"}, std::pair{"F cb", "1 + cb"}, std::pair{"F cb", "cb - cb"},
           std::pair{"F cb", "(*cb) + 1"}, std::pair{"F cb", "cb < cb"}, std::pair{"F cb", "cb[0]"},
           std::pair{"F *pp", "(**pp) + 1"}, std::pair{"F *pp", "(*pp) + 1"},
           // These two valid pointer expressions are deferred in the callback subset.
           std::pair{"F cb", "cb"}, std::pair{"F *pp", "*pp"}}) {
    const auto suffix = std::format(" int cb; int reg({}, int a[sizeof({})]);", parameter, operand);
    const auto ordinary = "typedef int *F;" + suffix;
    const auto control = pp::preprocess(session, ordinary, file);
    check(control.diags.empty() && analyze(control.region).has_value(), ordinary);
    const auto callback = "typedef int (*F)(int);" + suffix;
    const auto invalid = pp::preprocess(session, callback, file);
    const auto result = analyze(invalid.region);
    const auto* error = result ? nullptr : std::get_if<c23::PrototypeError>(&result.error().failure);
    check(invalid.diags.empty() && error && error->problem == c23::PrototypeProblem::unsupported_array_bound &&
          invalid.region.site(result.error().at.offset).offset == callback.find("sizeof"), callback);
  }
  constexpr std::string_view later = "typedef int (*F)(int); int reg(F cb, int n, int a[sizeof(n)]);";
  const auto later_input = pp::preprocess(session, later, file);
  check(later_input.diags.empty() && analyze(later_input.region).has_value(), later);

  constexpr std::string_view cv = "typedef const int (*Metric)(int); typedef int (*Metric)(int);";
  const auto spelling = pp::preprocess(session, cv, file);
  const auto clang = analyze(spelling.region, ast::Compatibility::clang);
  const auto* conflict = clang ? nullptr : std::get_if<c23::TranslationUnitProblem>(&clang.error().failure);
  check(spelling.diags.empty() && analyze(spelling.region) && analyze(spelling.region, ast::Compatibility::gcc) &&
        conflict && *conflict == c23::TranslationUnitProblem::conflicting_typedef_type && clang.error().previous &&
        spelling.region.site(clang.error().at.offset).offset == cv.rfind("Metric") &&
        spelling.region.site(clang.error().previous->offset).offset == cv.find("Metric"),
        "direct and callback return CV have the same profile-specific compatibility");
  for (const auto qualifier : {"restrict", "__restrict__"}) {
    const auto code = std::format("typedef int (*{} Method)(int);", qualifier);
    const auto restricted = pp::preprocess(session, code, file);
    const auto result = analyze(restricted.region);
    const auto* error = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
    check(restricted.diags.empty() && error && *error == c23::TranslationUnitProblem::restricted_function_pointer &&
          restricted.region.site(result.error().at.offset).offset == code.find(qualifier), code);
  }
}

// N3096 §§6.7.3, 6.7.6.2–3 and 6.7.8. Qualifying the array
// synonym qualifies each pointer slot, independently of its pointee.
void pointer_array_typedefs() {
  constexpr auto file = "/c23-unit/pointer-array-typedefs.c";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  constexpr std::string_view text =
      "typedef int *Alias[2]; typedef int *P, *const Frozen[2], **Chain[1]; typedef P Alias[1 + 1]; "
      "int value; static const Alias saved = {&value}; "
      "int read(int *const *); int read(const Alias p) { return *p[0]; } "
      "int use(void) { typedef int *Block[2], **Links[1]; typedef P Block[2]; "
      "static const Block local = {&value}; Block a = {&value}, b = {}; Links links = {a}; "
      "{ typedef const int *Alias[3]; Alias inner = {}; inner[1] = &value; } "
      "const Alias after = {&value}; *after[0] = 7; return read(after); }";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->standalone_aliases.size() == 3 && unit->objects.size() == 2 &&
        unit->functions.size() == 3 && unit->functions[1].definition && unit->functions[2].definition, text);
  const auto integer = ast::builtin(in, ast::Builtin::int_);
  const auto pointer = ast::pointer_to(in, integer);
  const auto fixed = ast::with_cv(pointer, ast::Cv::const_);
  const auto adjusted = ast::pointer_to(in, fixed);
  const auto array = [&](ast::QualType element, unsigned count) {
    return ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, count));
  };
  const auto slots = array(pointer, 2);
  const auto frozen = array(fixed, 2);
  const auto chain = array(ast::pointer_to(in, pointer), 1);
  if (unit && unit->standalone_aliases.size() == 3 && unit->objects.size() == 2 && unit->functions.size() == 3 &&
      unit->functions[1].definition && unit->functions[2].definition) {
    const std::array types{slots, frozen, chain};
    constexpr std::array names{"Alias", "Frozen", "Chain"};
    for (unsigned i = 0; i < types.size(); ++i) {
      const auto& alias = unit->standalone_aliases[i];
      check(in.canonical(alias.type) == types[i] && in.names.spelling(alias.name) == names[i] &&
            input.region.site(alias.first_token).offset == text.find(names[i]), text);
    }
    const auto& read = unit->functions[1];
    const auto params = in.seqs.elements(read.definition->body.locals);
    check(read.declaration.type == unit->functions[0].declaration.type &&
          read.declaration.entity == unit->functions[0].declaration.entity && params.size() == 1 &&
          in.canonical(params[0].type) == adjusted, text);
    const auto& fn = *unit->functions[2].definition;
    const auto locals = in.seqs.elements(fn.body.locals);
    const auto inner = array(ast::pointer_to(in, ast::with_cv(integer, ast::Cv::const_)), 3);
    const std::array expected{frozen, slots, slots, chain, inner, frozen};
    check(locals.size() == expected.size() && fn.static_locals.size() == 1, text);
    if (locals.size() == expected.size()) {
      for (unsigned i = 0; i < expected.size(); ++i) check(in.canonical(locals[i].type) == expected[i], text);
      const auto& saved = unit->objects[1];
      const auto local = in.ast.get<ast::StaticVar>(locals[0].decl);
      check(in.canonical(saved.type) == frozen && saved.initializer && saved.entity != locals[0].entity &&
            local.init.id == ast::NodeId::none && local.value == saved.initializer->value &&
            in.values.is<ast::VAggregate>(local.value), text);
      const auto call = in.ast.get<ast::Call>(returned_expression(in, fn));
      const auto args = in.ast.children(call.args);
      check(call.function == read.declaration.entity && args.size() == 1, text);
      if (args.size() == 1) {
        const auto decay = in.ast.get<ast::ImplicitConversion>(args[0].id);
        check(decay.conversion == ast::ConversionKind::array_to_pointer && decay.info.type == adjusted &&
              in.ast.get<ast::LocalRef>(decay.operand.id).local == 5, text);
      }
    }
  }

  constexpr std::string_view synonyms =
      "typedef int *Slots[2]; typedef const Slots Locked; int read(int *const *); "
      "int read(Locked p) { return *p[0]; }";
  const auto synonyms_input = pp::preprocess(synonyms, file);
  const auto named = analyze(synonyms_input.region);
  check(synonyms_input.diags.empty() && named && named->standalone_aliases.size() == 2 &&
        in.canonical(named->standalone_aliases[1].type) == frozen && named->functions.size() == 2 &&
        named->functions[0].declaration.type == named->functions[1].declaration.type, synonyms);

  constexpr std::string_view erased =
      "typedef void *Slots[2]; void clear(Slots p) { p[0] = nullptr; } "
      "void use(void) { typedef void *Local[2]; Local a = {}; clear(a); }";
  const auto erased_input = pp::preprocess(erased, file);
  check(erased_input.diags.empty() && analyze(erased_input.region), erased);

  // Adjustment reserves one level, including any stars hidden in P.
  for (const bool block : {false, true}) {
    const auto source = [block](unsigned count) {
      std::string result;
      if (block) result += "void f(void) { ";
      result += "typedef int *P; typedef P ";
      result.append(count, '*');
      result += block ? "Table[1]; Table local; }" : "Table[1]; int f(Table);";
      return result;
    };
    const auto limit = pp::preprocess(source(126), file);
    check(limit.diags.empty() && analyze(limit.region), "127 pointer levels leave room for decay");
    const auto code = source(127);
    const auto bad = pp::preprocess(code, file);
    const auto result = analyze(bad.region);
    const auto* body = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
    const auto* problem = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
    check(bad.diags.empty() &&
          (block ? body && has_return_problem(*body, c23::IntReturnBodyProblem::unsupported_local_declarator)
                 : problem && *problem == c23::TranslationUnitProblem::unsupported_array_typedef_element) &&
          bad.region.site(result.error().at.offset).offset == code.find('['), code);
  }
}

// N3096 §§6.2.3, 6.7.2.1 and 6.7.2.3. Each untagged definition
// introduces a distinct type and a separate member name space.
void record_definitions() {
  constexpr auto file = "/c23-unit/record-typedefs.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view source =
      "int value;\n"
      "typedef struct { int value; unsigned short count; } First;\n"
      "typedef struct { int value; unsigned short count; } Second;\n"
      "typedef First First;\n";
  const auto& target = ast::x86_64_linux;
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  const auto identities = [&](ast::Fp128 owner, bool reorder) {
    pp::Session session(host, config);
    ast::Interners in;
    if (reorder) {
      (void)in.names.intern("Second");
      (void)in.names.intern("count");
    }
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, source, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, owner,
                                                    item, input.region, &arena);
    std::vector<ast::Fp128> result;
    check(input.diags.empty() && unit && unit->records.size() == 2 && unit->objects.size() == 1 &&
          unit->standalone_aliases.empty() && unit->functions.empty(), source);
    if (!unit || unit->records.size() != 2 || unit->objects.size() != 1) return result;
    const auto remember = [&](ast::EntityId entity) {
      const auto fp = in.entities.fp(entity);
      check(entity != ast::EntityId::none && std::ranges::find(result, fp) == result.end(),
            "record, alias, members and file object each have their own identity");
      result.push_back(fp);
    };
    remember(unit->objects.front().entity);
    std::size_t start = 0;
    for (const auto& record : unit->records) {
      const auto keyword = source.find("struct", start);
      const auto name = source.find(start == 0 ? "First" : "Second");
      check(input.region.site(record.struct_token).offset == keyword &&
            input.region.site(record.name_token).offset == name && record.members.size() == 2 &&
            record.type == in.canonical(record.type) && in.types.is<ast::TClass>(record.type), source);
      if (in.types.is<ast::TClass>(record.type)) remember(in.types.get<ast::TClass>(record.type).entity);
      remember(record.alias);
      if (record.members.size() == 2) {
        const auto member = [&](unsigned index, std::string_view spelling, ast::Builtin builtin) {
          const auto& field = record.members[index];
          check(in.names.spelling(field.name) == spelling && field.type == ast::builtin(in, builtin) &&
                input.region.site(field.name_token).offset == source.find(spelling, keyword), spelling);
          remember(field.entity);
        };
        member(0, "value", ast::Builtin::int_);
        member(1, "count", ast::Builtin::unsigned_short);
      }
      start = name;
    }
    return result;
  };
  const auto first = identities(ast::seed(file), false);
  check(first == identities(ast::seed(file), true), "record identities are independent of name interning order");
  const auto other = identities(ast::seed("/c23-unit/other-record.c"), false);
  if (first.size() == 9 && other.size() == 9) {
    check(first.front() == other.front(), "the file object has external linkage");
    for (std::size_t i = 1; i < first.size(); ++i)
      check(first[i] != other[i], "record, alias and member identities belong to their translation unit");
  }

  // N3096 §§6.7.2.1 and 6.7.6.2 (#3507). The two spellings denote
  // one shared array type, including the scalar element qualifiers.
  {
    constexpr std::string_view fields =
        "#define COUNT 0x3u\n"
        "typedef struct { char mark; const volatile int words[COUNT]; short end; } Key;\n"
        "typedef struct { const volatile int digits[03L]; } Digits;\n";
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, fields, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                    item, input.region, &arena);
    if (input.diags.empty() && unit && unit->records.size() == 2 && unit->records[0].members.size() == 3 &&
        unit->records[1].members.size() == 1) {
      const auto& words = unit->records[0].members[1];
      const auto element = ast::builtin(in, ast::Builtin::int_, ast::Cv::const_volatile);
      const auto three = ast::int_value(in, target, target.size_type, 3);
      check(words.type == ast::array_of(in, target, element, three) && words.type == unit->records[1].members[0].type,
            "a fixed member is a qualified-element array even after macro expansion");
      check(input.region.site(words.name_token).offset == fields.find("words") &&
            input.region.locs[words.name_token + 2].expansion != 0,
            "retain the original member name and the expanded bound's source");
    } else {
      check(false, fields);
    }
    constexpr std::string_view malformed = "typedef struct { int digits[08]; } Key;";
    const auto bad = pp::preprocess(session, malformed, file);
    const auto invalid = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                       item, bad.region, &arena);
    check(!bad.diags.empty() && !invalid && bad.region.site(invalid.error().at.offset).offset == malformed.find("08"),
          "a malformed octal member extent keeps its preprocessing diagnostic and source token");
  }

  // N3096 §§6.2.3 and 6.7.2.3/1,4 (#3521). A repeated definition
  // has one tag and does not reserve the spelling in ordinary scope.
  for (const std::string_view text : {
           "int Stamp; struct Stamp { int Stamp[2]; }; struct Stamp { int Stamp[2U]; };",
           "struct Stamp { int Stamp[2]; }; typedef int Stamp; struct Stamp { int Stamp[02]; }; Stamp object;"}) {
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, text, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                    item, input.region, &arena);
    check(input.diags.empty() && unit && unit->records.size() == 1 && unit->objects.size() == 1, text);
    if (!unit || unit->records.size() != 1 || unit->objects.size() != 1) continue;
    const auto& tag = unit->records.front();
    const auto keyword = text.find("struct");
    const auto name = text.find("Stamp", keyword);
    check(tag.alias == ast::EntityId::none && input.region.site(tag.struct_token).offset == keyword &&
          input.region.site(tag.name_token).offset == name && tag.members.size() == 1 &&
          input.region.site(tag.members.front().name_token).offset == text.find("Stamp", name + 1) &&
          in.types.is<ast::TClass>(tag.type) &&
          in.canonical(unit->objects.front().type) == ast::builtin(in, ast::Builtin::int_),
          "the canonical tag keeps its first source anchors and is independent of the ordinary object type");
  }

  {
    constexpr std::string_view text =
        "struct Tag { int value; }; typedef struct { int value; } Tag; struct Tag { int value; };";
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, text, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                    item, input.region, &arena);
    check(input.diags.empty() && unit && unit->records.size() == 2 && unit->records[0].alias == ast::EntityId::none &&
          unit->records[1].alias != ast::EntityId::none && !in.same_type(unit->records[0].type, unit->records[1].type),
          "a tag and an equally spelled typedef for a tagless record denote distinct types");
  }

  // N3096 §§6.7.2.1 and 6.7.6.1 (#3520). The qualifiers on either
  // side of the star belong to different levels of the canonical type.
  {
    constexpr std::string_view text =
        "typedef struct { const char *volatile zone; void *const payload; volatile int *const volatile data; } Key;";
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, text, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                    item, input.region, &arena);
    check(input.diags.empty() && unit && unit->records.size() == 1 && unit->records[0].members.size() == 3, text);
    if (unit && unit->records.size() == 1 && unit->records[0].members.size() == 3) {
      const auto field = [&](unsigned index, std::string_view name, ast::QualType element, ast::Cv cv) {
        const auto& member = unit->records[0].members[index];
        check(member.type == ast::with_cv(ast::pointer_to(in, element), cv) &&
              input.region.site(member.name_token).offset == text.find(name), name);
      };
      field(0, "zone", ast::builtin(in, ast::Builtin::char_, ast::Cv::const_), ast::Cv::volatile_);
      field(1, "payload", ast::builtin(in, ast::Builtin::void_), ast::Cv::const_);
      field(2, "data", ast::builtin(in, ast::Builtin::int_, ast::Cv::volatile_), ast::Cv::const_volatile);
    }
  }

  // N3096 §§6.2.3, 6.7.2.1, 6.7.2.3 and 6.7.8 (#3526).
  // A member's name does not hide a typedef from subsequent members.
  {
    constexpr std::string_view text =
        "typedef char Byte; typedef Byte Unit;\n"
        "struct Mark { const Unit *volatile cell; Byte Byte[2]; Unit other; };\n"
        "struct Mark { const char *volatile cell; char Byte[2]; char other; };\n"
        "typedef struct { Byte x; } Pair;";
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, text, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                    item, input.region, &arena);
    check(input.diags.empty() && unit && unit->records.size() == 2 && unit->records[0].members.size() == 3 &&
          unit->records[1].members.size() == 1, text);
    if (unit && unit->records.size() == 2 && unit->records[0].members.size() == 3 &&
        unit->records[1].members.size() == 1) {
      const auto& fields = unit->records[0].members;
      const auto byte = ast::builtin(in, ast::Builtin::char_);
      const auto pointer = ast::pointer_to(in, ast::with_cv(byte, ast::Cv::const_));
      const auto two = ast::int_value(in, target, target.size_type, 2);
      check(in.canonical(fields[0].type) == ast::with_cv(pointer, ast::Cv::volatile_) &&
            in.canonical(fields[1].type) == ast::array_of(in, target, byte, two) &&
            input.region.site(fields[1].name_token).offset == text.find("Byte[2]"),
            "pointer and fixed array fields keep their canonical types and first declaration sites");
      check(in.types.is<ast::STypedef>(fields[2].type) && in.canonical(fields[2].type) == byte &&
            in.types.is<ast::STypedef>(unit->records[1].members[0].type) &&
            in.canonical(unit->records[1].members[0].type) == byte,
            "both named and tagless records preserve the written scalar alias");
    }
  }

  using enum c23::TranslationUnitProblem;
  const auto reject = [&](std::string_view text, std::string_view token, c23::TranslationUnitProblem expected,
                          bool note = false, std::string_view prior = {}) {
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, text, file);
    const auto result = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                      item, input.region, &arena);
    const auto* problem = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
    check(input.diags.empty() && problem && *problem == expected && result.error().at.item == item &&
          input.region.site(result.error().at.offset).offset == text.rfind(token) &&
          result.error().previous.has_value() == note &&
          (!note || (result.error().previous->item == item &&
                     input.region.site(result.error().previous->offset).offset == text.find(prior.empty() ? token : prior))),
          text);
  };
  // #3661 and #3824, N3096 §§6.2.3, 6.2.7, 6.7.2.1, 6.7.2.3 and 6.7.8.
  // Adapt baeb30e09 and b900e84b5 to the shared FileScopeRecord.
  {
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](std::string_view text) {
      const auto input = pp::preprocess(session, text, file);
      check(input.diags.empty(), text);
      return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                           item, input.region, &arena);
    };
    const auto repeated = analyze(
        "union Layout { char bytes[9]; long word; };"
        "union Layout { char bytes[9]; signed long int word; };"
        "typedef union Layout Layout;");
    check(repeated && repeated->records.size() == 2 && repeated->records[0].union_ &&
          repeated->records[0].members.size() == 2 && repeated->records[1].members.empty() &&
          repeated->records[1].alias != ast::EntityId::none && repeated->records[0].type == repeated->records[1].type,
          "compatible union definitions and a same-spelled split typedef share one layout");
    const auto combined = analyze(
        "typedef int (*Action)(int); typedef unsigned long Counter;"
        "typedef union Payload { struct Node *node; void *data; unsigned char byte; Action fn; Counter n; } Value;"
        "typedef union Other { struct Node *node; void *data; unsigned char byte; Action fn; Counter n; } Other;");
    check(combined && combined->objects.empty() && combined->functions.empty() && combined->records.size() == 2 &&
          combined->records[0].union_ && combined->records[1].union_ && combined->records[0].members.size() == 5 &&
          combined->records[1].members.size() == 5 && combined->records[0].type != combined->records[1].type &&
          combined->records[0].alias != ast::EntityId::none && combined->records[1].alias != ast::EntityId::none &&
          in.types.is<ast::STypedef>(combined->records[0].members[3].type) &&
          in.types.is<ast::STypedef>(combined->records[0].members[4].type),
          "different tags with equal fields keep distinct nominal types and written callback and scalar aliases");
  }
  reject("union Layout { int a; char b; }; union Layout { char b; int a; };",
         "Layout", incompatible_union_definition, true);
  reject("struct Tag; typedef union Tag Alias;", "Tag", conflicting_tag_kind, true);
  reject("struct Tag; typedef union Tag { int value; } Alias;", "Tag", conflicting_tag_kind, true);
  reject("union Tag; enum Tag : unsigned int;", "Tag", conflicting_tag_kind, true);
  reject("enum Tag : unsigned int; typedef union Tag { int n; } Alias;", "Tag", conflicting_tag_kind, true);
  reject("union Tag; struct Box { struct Tag *member; };", "Tag", conflicting_tag_kind, true);
  reject("typedef int Alias; typedef union Tag { int value; } Alias;", "Alias", conflicting_typedef_type, true);
  reject("typedef union Tag { int code; long code; } Alias;", "code", duplicate_member, true);
  reject("union Tag { struct { int n; } child; };", "struct", unsupported_record_member);
  reject("union Tag *lookup(void);", "union", unsupported_declaration_specifier);
  reject("typedef union Tag *Pointer;", "*", unsupported_typedef_declarator);
  reject("typedef union Tag Alias; typedef Alias *Pointer;", "*", unsupported_typedef_declarator);
  reject("typedef union Tag { int n; } *Pointer;", "*", expected_typedef_name);
  reject("typedef union Tag { int n; };", ";", expected_typedef_name);
  reject("typedef union Tag { int n; } Alias, Other;", ",", unsupported_typedef_declarator);
  // #3639, N3096 §6.7.2.1. Adapt 352649bb8 to the shared record representation.
  {
    pp::Session session(host, config);
    ast::Interners in;
    sema::Types types(in, target);
    std::pmr::monotonic_buffer_resource arena;
    const auto inspect = [&](bool overlap) -> std::optional<ast::QualType> {
      const auto text = std::format("typedef {} {{ unsigned char bytes[9]; unsigned long long word; }} Overlay;",
                                    overlap ? "union" : "struct");
      const auto input = pp::preprocess(session, text, file);
      const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                      item, input.region, &arena);
      if (!input.diags.empty() || !unit || unit->records.size() != 1 || !unit->objects.empty()) return std::nullopt;
      const auto& record = unit->records.front();
      if (record.union_ != overlap || record.members.size() != 2 || !in.types.is<ast::TClass>(record.type) ||
          input.region.site(record.struct_token).offset != text.find(overlap ? "union" : "struct")) return std::nullopt;
      const auto bytes = types.fixed_scalar_placement(record.members[0].type);
      const auto word = types.fixed_scalar_placement(record.members[1].type);
      if (!bytes || !word) return std::nullopt;
      const auto entity = in.types.get<ast::TClass>(record.type).entity;
      const auto layout = ast::record_layout({}, std::array{*bytes, *word}, record.union_, true, std::to_underlying(entity));
      if (layout.overflow || layout.size != (overlap ? 16u : 24u) || layout.align != 8 ||
          layout.offsets != std::vector<std::uint64_t>{0, overlap ? 0u : 16u}) return std::nullopt;
      return record.type;
    };
    const auto overlay = inspect(true);
    const auto sequential = inspect(false);
    check(overlay && sequential && *overlay != *sequential,
          "the same members overlap in the union and occupy separate offsets in the distinct struct");
  }
  reject("typedef union { int code; long code; } Value;", "code", duplicate_member, true);
  reject("typedef union { int value; char tail[]; } Value;", "[", unsupported_flexible_member);
  reject("struct Opaque; typedef union { struct Opaque entry; int id; } Value;",
         "struct Opaque entry", incomplete_record_member, true, "Opaque;");
  reject("struct Ready { int n; }; typedef union { struct Ready entry; } Value;",
         "struct Ready entry", unsupported_record_member);
  reject("typedef union { int n; } Value; typedef union { int n; } Value;", "Value", conflicting_typedef_type, true);
  reject("typedef union { int n; } Value; typedef struct { int n; } Value;", "Value", conflicting_typedef_type, true);
  reject("typedef struct { int x; long x; } Pair;", "x", duplicate_member, true);
  // N3096 §§6.7.2.3, 6.7.8 (#3595). Reconcile the body and the ordinary alias separately.
  reject("struct Frame { int value; }; typedef struct Frame { long value; } Image;",
         "Frame", incompatible_struct_definition, true);
  reject("typedef struct First *Alias; typedef struct Second *Alias;", "Alias", conflicting_typedef_type, true);
  reject("typedef struct First *Alias; typedef const struct First *Alias;", "Alias", conflicting_typedef_type, true);
  reject("typedef struct First *const Alias; typedef struct First *Alias;", "Alias", conflicting_typedef_type, true);
  // #3641, N3096 §§6.2.3, 6.7.2.3, 6.7.6.1 and 6.7.8.
  // Adapt 2269e9e9f without tying alias anchors to a particular record count.
  {
    constexpr std::string_view text =
        "typedef struct Opaque Opaque;\n"
        "typedef const Opaque *Cursor; int inspect(Cursor);\n"
        "struct Opaque { int value; };\n"
        "typedef struct Opaque Opaque; int inspect(Cursor);\n"
        "typedef struct Opaque View;\n";
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, text, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                    item, input.region, &arena);
    check(input.diags.empty() && unit && !unit->records.empty() && unit->functions.size() == 2 &&
          unit->objects.empty(), text);
    if (unit && !unit->records.empty() && unit->functions.size() == 2) {
      const auto nominal = unit->records.front().type;
      const auto tag = in.types.get<ast::TClass>(nominal).entity;
      std::vector<ast::u32> anchors;
      unsigned declarations = 0, definitions = 0;
      for (const auto& entry : unit->records) {
        if (entry.declaration_token) {
          ++declarations;
          check(*entry.declaration_token == 2 && entry.type == nominal, "only the initial tag supplies its anchor");
        }
        if (!entry.members.empty()) {
          ++definitions;
          check(entry.type == nominal && entry.members.size() == 1, "the original incomplete tag acquires its body");
        }
        if (entry.alias != ast::EntityId::none) {
          check(entry.alias != tag, "the ordinary alias and tag occupy separate namespaces");
          anchors.push_back(entry.alias_token);
        }
      }
      check(declarations == 1 && definitions == 1 && anchors.size() == 3 && anchors.front() == 3 &&
            input.region.site(anchors[1]).offset == text.find("Cursor") &&
            input.region.site(anchors[2]).offset == text.find("View"),
            "a compatible repeat introduces neither a second anchor nor a second layout");
      const auto& first = unit->functions.front();
      const auto& repeat = unit->functions.back();
      const auto params = in.seqs.elements(in.types.get<ast::TFunction>(first.declaration.type).params);
      check(first.declaration.type == repeat.declaration.type && first.group.identity == repeat.group.identity &&
            params.size() == 1 && params.front() == ast::pointer_to(in, in.qualified(nominal, ast::Cv::const_)),
            "a pointer to the incomplete alias retains the same qualified pointee after completion");
    }
  }
  reject("typedef struct First Alias; typedef struct Second Alias;", "Alias", conflicting_typedef_type, true);
  reject("int Alias; typedef struct Tag Alias;", "Alias", object_name_conflict, true);
  reject("typedef struct Tag Alias; int Alias(void);", "Alias", ordinary_name_conflict, true);
  reject("typedef const struct Tag Alias;", "Alias", unsupported_typedef_declarator);
  reject("typedef struct Tag Alias, View;", ",", unsupported_typedef_declarator);
  reject("typedef struct Tag Alias; Alias value;", "Alias", unsupported_record_use);
  reject("typedef struct { int x; } Pair; typedef Pair *(*Factory)(void);", "(*Factory", unsupported_typedef_declarator);
  reject("typedef struct { int x; } Pair; typedef Pair **Alias;", "**", unsupported_typedef_declarator);
  reject("typedef struct { int x; } Pair; typedef Pair *Alias[2];", "[", unsupported_typedef_declarator);
  reject("typedef struct { int x; } Pair; typedef Pair *Link; typedef Pair *const Link;",
         "Link", conflicting_typedef_type, true);
  reject("typedef struct { int x; } Pair; typedef struct { int x; } Other; "
         "typedef Pair *Link; typedef Other *Link;", "Link", conflicting_typedef_type, true);
  reject("typedef struct Tag **Alias;", "**", unsupported_typedef_declarator);
  reject("typedef struct Tag (*Alias);", "(", unsupported_typedef_declarator);
  reject("typedef struct Tag *Alias[2];", "[", unsupported_typedef_declarator);
  reject("typedef struct One { int value; } Alias; typedef struct Two { int value; } Alias;",
         "Alias", conflicting_typedef_type, true);
  reject("int Alias(void); typedef struct Frame { int value; } Alias;", "Alias", ordinary_name_conflict, true);
  reject("typedef struct Frame { int value; } Alias; int Alias(void);", "Alias", ordinary_name_conflict, true);
  reject("int Alias; typedef struct Frame { int value; } Alias;", "Alias", object_name_conflict, true);
  reject("enum { Alias }; typedef struct Frame { int value; } Alias;", "Alias", enumerator_name_conflict, true);
  reject("typedef struct { int x; } Pair; typedef struct { int x; } Pair;", "Pair", conflicting_typedef_type, true);
  reject("typedef int Pair; typedef struct { int x; } Pair;", "Pair", conflicting_typedef_type, true);
  reject("typedef struct { int x; } Pair; typedef int Pair;", "Pair", conflicting_typedef_type, true);
  reject("typedef struct { int x; } Pair; int Pair;", "Pair", object_name_conflict, true);
  reject("struct Mark { Unknown value; }; typedef int Unknown;", "Unknown value", unsupported_record_member);
  // N3096 §§6.7.2.1, 6.7.6.1–2 and 6.7.8 (#3601).
  reject("typedef int *Pointer; struct Mark { Pointer *p; };", "*p", unsupported_member_declarator);
  reject("typedef void *Handle; struct Mark { Handle item[0]; };", "0", invalid_object_array_bound);
  reject("typedef void *Handle; struct Mark { Handle item; int item; };", "item", duplicate_member, true);
  reject("typedef int (*Dispatch)(int); struct Mark { Dispatch *p; };", "*p", unsupported_member_declarator);
  reject("typedef int (*Dispatch)(int); typedef int (*Other)(long); "
         "struct Mark { Dispatch f; }; struct Mark { Other f; };", "Mark", incompatible_struct_definition, true);
  {
    constexpr std::string_view text =
        "typedef int (*Dispatch)(int); typedef Dispatch Handler; "
        "typedef struct Event *EventRef; struct Mark { Handler const actions[2]; EventRef event; };";
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, text, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                    item, input.region, &arena);
    check(input.diags.empty() && unit && !unit->records.empty() && unit->records.back().members.size() == 2, text);
    if (unit && !unit->records.empty() && unit->records.back().members.size() == 2) {
      const auto& fields = unit->records.back().members;
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      const auto fn = ast::function_type(in, integer, std::array{integer}, {.linkage = ast::LangLinkage::c});
      const auto pointer = ast::with_cv(ast::pointer_to(in, fn), ast::Cv::const_);
      const auto two = ast::int_value(in, target, target.size_type, 2);
      check(in.types.is<ast::TArray>(fields[0].type) &&
            in.types.is<ast::STypedef>(in.types.get<ast::TArray>(fields[0].type).elem) &&
            in.canonical(fields[0].type) == ast::array_of(in, target, pointer, two) &&
            in.types.is<ast::STypedef>(fields[1].type) &&
            in.canonical(fields[1].type) == ast::pointer_to(in, unit->records.front().type),
            "a callback array retains its element alias and a pointer denotes the earlier incomplete tag");
    }
  }
  reject("typedef int Row[2]; struct Mark { Row values; };", "Row values", unsupported_record_member);
  // N3096 §§6.2.3, 6.7.2.1 and 6.7.2.3 (#3530). The ordinary
  // typedef cannot complete a structure tag, nor can a later definition.
  reject("typedef int Item; struct Box { struct Item value; };", "struct Item", incomplete_record_member);
  reject("struct Box { struct Box self; };", "struct Box self", incomplete_record_member, true, "Box {");
  reject("struct Box; struct Box; struct Box { struct Box self; };",
         "struct Box self", incomplete_record_member, true, "Box;");
  reject("struct Box { const struct Late value; }; struct Late { int x; };",
         "struct Late value", incomplete_record_member);
  reject("struct Box { int x; }; struct Box { struct Box self; };",
         "Box {", incompatible_struct_definition, true);
  reject("struct Box { struct Inner { int x; } value; };", "struct Inner", unsupported_record_member);
  // #3759, N3096 §§6.7.2.1, 6.7.6.1. Exercise the inclusive implementation
  // limit as well as the formerly deferred double pointer.
  for (unsigned depth : {2u, 128u}) {
    const auto text = "struct Item { int x; }; struct Box { struct Item " + std::string(depth, '*') + "value; };";
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, text, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                    item, input.region, &arena);
    if (!input.diags.empty() || !unit || unit->records.size() != 2 || unit->records.back().members.size() != 1) {
      check(false, text);
      continue;
    }
    auto expected = unit->records.front().type;
    for (unsigned i = 0; i < depth; ++i) expected = ast::pointer_to(in, expected);
    const auto& member = unit->records.back().members.front();
    check(member.type == expected && input.region.site(member.name_token).offset == text.find("value"), text);
  }
  reject("struct Box { struct Box *const *value; }; struct Box { struct Box **const value; };",
         "Box {", incompatible_struct_definition, true);
  const std::string excessive(129, '*');
  reject("struct Box { struct Box " + excessive + "value; };", excessive, unsupported_member_declarator);
  reject("struct Item { int x; }; struct Box { struct Item *(*value); };", "(", unsupported_member_declarator);
  reject("struct Box { int **value; };", "**", unsupported_member_declarator);
  reject("struct Item { struct Item *links[0]; };", "0", invalid_object_array_bound);
  reject("struct Box { struct Item *value; struct Item copy; };",
         "struct Item copy", incomplete_record_member, true, "Item *value");
  reject("struct Box { struct Item *slots[2]; }; struct Box { struct Other *slots[2]; };",
         "Box", incompatible_struct_definition, true);
  reject("struct A { int x; }; struct B { int x; }; struct Box { struct A x; }; struct Box { struct B x; };",
         "Box", incompatible_struct_definition, true);
  // #3648, N3096 §§6.2.3/1, 6.7.2.1/2–3,15–19 and 6.7.2.3/9.
  // The outer field and each child have independent member namespaces.
  {
    constexpr std::string_view source_text =
        "typedef struct { int key; const union { int key; } volatile first; "
        "struct { int key; } second; } Pair;";
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, source_text, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                    item, input.region, &arena);
    check(input.diags.empty() && unit && unit->records.size() == 1 && unit->objects.empty(), source_text);
    if (unit && unit->records.size() == 1) {
      const auto& outer = unit->records.front();
      check(outer.inline_records.size() == 2 && outer.members.size() == 3, "both named children belong to Pair");
      if (outer.inline_records.size() == 2 && outer.members.size() == 3) {
        const auto& left = outer.inline_records[0];
        const auto& right = outer.inline_records[1];
        check(!outer.members[0].inline_record && outer.members[1].inline_record == 0 &&
              outer.members[2].inline_record == 1 && left.union_ && !right.union_ && left.type != right.type &&
              outer.members[1].type == in.qualified(left.type, ast::Cv::const_volatile) &&
              outer.members[2].type == right.type, "combine qualifiers around the child definition on the field");
        check(left.declaration_token && right.declaration_token &&
              input.region.site(*left.declaration_token).offset == source_text.find("union") &&
              input.region.site(*right.declaration_token).offset == source_text.rfind("struct") &&
              left.alias == ast::EntityId::none && right.alias == ast::EntityId::none &&
              left.name_token == outer.members[1].name_token && right.name_token == outer.members[2].name_token &&
              input.region.site(left.name_token).offset == source_text.find("first") &&
              input.region.site(right.name_token).offset == source_text.find("second"),
              "child definitions retain both keyword and declarator anchors without adding ordinary aliases");
      }
    }
  }
  reject("typedef struct { union { int code; int code; } child; } Box;", "code", duplicate_member, true);
  reject("typedef union { struct { int x; } item; int item; } Box;", "item", duplicate_member, true);
  reject("typedef struct { union { int x; }; } Box;", "; } Box", unsupported_member_declarator);
  reject("typedef struct { union { int x; } *child; } Box;", "*child", unsupported_member_declarator);
  reject("typedef struct { union { int x; } child[3]; } Box;", "[", unsupported_member_declarator);
  reject("struct Box { union { int x; } child; };", "union", unsupported_record_member);
  reject("typedef struct { union { struct { int x; } inner; } child; } Box;",
         "struct { int", unsupported_record_member);
  // #3654. N3096 §§6.2.3, 6.7.2.1, 6.7.2.3 and 6.7.8.
  // A prior ordinary alias supplies the source of an incomplete type.
  reject("typedef struct Item Element; struct Item { const Element self; };",
         "Element self", incomplete_record_member, true, "Element;");
  reject("typedef struct Tag Item; typedef Item Copy; struct Box { Copy value; }; struct Tag { int n; };",
         "Copy value", incomplete_record_member, true, "Copy;");
  reject("typedef struct { int n; } Item; struct Box { Item *value; };", "*value", unsupported_member_declarator);
  // #3868 and #4420. N3096 §§6.2.5, 6.6, 6.7.2.1, 6.7.2.3 and
  // 6.7.6.2. Retain the first spelling of equivalent tag and alias fields.
  {
    constexpr std::string_view declaration = "typedef struct Item { int key; char pad; } Item; ";
    constexpr std::string_view direct = "struct Box { const struct Item values[3]; int tail; }; ";
    constexpr std::string_view alias = "struct Box { Item const values[1 + 2]; int tail; }; ";
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto inspect = [&](bool named) -> std::optional<ast::EntityId> {
      const auto text = std::format("{}{}{}", declaration, named ? direct : alias, named ? alias : direct);
      const auto input = pp::preprocess(session, text, file);
      const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                      item, input.region, &arena);
      if (!input.diags.empty() || !unit || unit->records.size() != 2 || unit->records.back().members.size() != 2)
        return std::nullopt;
      const auto& fields = unit->records.back().members;
      if (!in.types.is<ast::TArray>(fields[0].type)) return std::nullopt;
      const auto element = in.types.get<ast::TArray>(fields[0].type).elem;
      const auto qualified = in.qualified(unit->records.front().type, ast::Cv::const_);
      const auto count = ast::int_value(in, target, target.size_type, 3);
      if (in.types.is<ast::STypedef>(element) == named || in.canonical(element) != qualified ||
          in.canonical(fields[0].type) != ast::array_of(in, target, qualified, count) ||
          input.region.site(fields[0].name_token).offset != text.find("values") ||
          input.region.site(fields[1].name_token).offset != text.find("tail")) return std::nullopt;
      return fields[0].entity;
    };
    const auto from_tag = inspect(true);
    check(from_tag && from_tag == inspect(false), "tag and alias spellings publish one canonical array member");
  }
  reject("struct Item; struct Box { struct Item values[2]; };",
         "struct Item values", incomplete_record_member, true, "Item;");
  reject("typedef struct Tag Element; struct Box { const Element values[2]; };",
         "Element values", incomplete_record_member, true, "Element;");
  reject("typedef struct { int n; } Item; struct Box { Item values[3 - 3]; };", "3 -", invalid_object_array_bound);
  reject("struct Item { int x; }; struct Box { struct Item values[-1]; };", "-", invalid_object_array_bound);
  reject("int count; typedef struct { int x; } Item; struct Box { Item values[count]; };",
         "count]", unsupported_member_array_bound);
  reject("typedef struct { int n; char c; } Item; struct Box { Item values[1ULL << 60]; };",
         "1ULL", object_array_bound_too_large);
  reject("struct Item { int x; }; struct Box { int n; struct Item values[]; };", "[", unsupported_flexible_member);
  reject("typedef struct { int n; } Item; struct Box { Item values[2][3]; };", "[3]", unsupported_member_array_rank);
  reject("typedef union { int n; } Item; struct Box { Item values[2]; };", "[", unsupported_member_declarator);
  reject("typedef struct { int n; } Item; typedef union { Item values[2]; } Box;",
         "Item values", unsupported_record_member);
  reject("typedef struct { int n; } A; typedef struct { int n; } B; "
         "struct Box { A items[2]; }; struct Box { B items[2]; };", "Box", incompatible_struct_definition, true);
  reject("typedef struct Item { int n; } Alias; struct Box { Alias items[2]; }; "
         "struct Box { const struct Item items[2]; };", "Box", incompatible_struct_definition, true);
  reject("typedef struct { int n; } Item; typedef union { Item value; } Box;", "Item value", unsupported_record_member);
  reject("typedef struct Item { int n; } Alias; struct Box { const Alias member; }; "
         "struct Box { struct Item member; };", "Box", incompatible_struct_definition, true);
  reject("typedef struct { int n; } First; typedef struct { int n; } Second; "
         "struct Box { First member; }; struct Box { Second member; };", "Box", incompatible_struct_definition, true);
  {
    constexpr std::string_view text =
        "typedef struct Label { int size; } Payload; typedef const Payload ReadOnly; "
        "struct Row { int ReadOnly; ReadOnly volatile cell; }; "
        "struct Row { int ReadOnly; volatile const struct Label cell; };";
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, text, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                    item, input.region, &arena);
    check(input.diags.empty() && unit && !unit->records.empty() && unit->records.back().members.size() == 2, text);
    if (unit && !unit->records.empty() && unit->records.back().members.size() == 2) {
      const auto& cell = unit->records.back().members[1];
      check(in.types.is<ast::STypedef>(cell.type) &&
            in.canonical(cell.type) == in.qualified(unit->records.front().type, ast::Cv::const_volatile) &&
            input.region.site(cell.name_token).offset == text.find("cell"),
            "the member name leaves the outer typedef visible and the first spelling retains both qualifiers");
    }
  }
  {
    std::string chain = "typedef union { int value; char bytes[4]; } Alias1;\n";
    for (unsigned i = 2; i <= 64; ++i)
      chain += std::format("typedef struct {{ Alias{} child; }} Alias{};\n", i - 1, i);
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, chain, file);
    check(input.diags.empty() && c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                                item, input.region, &arena),
          "a union leaf and 63 enclosing record synonyms fit the by-value depth limit");
    reject(chain + "struct Excess { const Alias64 field; };", "Alias64 field", record_nesting_too_deep);
  }
  // #3530. Count the leaf in the longest by-value path, not the sum
  // of sibling depths, the last field's depth or the number of tags.
  {
    std::string chain = "struct R1 { int value; };\n";
    for (unsigned i = 2; i <= 63; ++i)
      chain += std::format("struct R{} {{ struct R{} child; }};\n", i, i - 1);
    chain += "struct Boundary { struct R63 deep; struct R62 near; struct R1 shallow; };\n"
             "struct Sibling { struct R1 shallow; struct R63 deep; };\n";
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, chain, file);
    const auto unit = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                    item, input.region, &arena);
    check(input.diags.empty() && unit && unit->records.size() == 65,
          "two independent paths of 64 complete records fit the supported nesting depth");
    const auto pointer = pp::preprocess(session, chain + "struct Link { struct Boundary *nodes[2]; };", file);
    check(pointer.diags.empty() && c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                                item, pointer.region, &arena),
          "an array of pointers does not extend the by-value path of a completed pointee");
    reject(chain + "struct TooDeep { struct R1 first; const struct Boundary extra; };",
           "struct Boundary extra", record_nesting_too_deep);
    reject(chain + "typedef struct { struct Sibling extra; } TooDeep;",
           "struct Sibling extra", record_nesting_too_deep);
  }
  reject("typedef struct { void context; } Pair;", "context", unsupported_record_member);
  reject("typedef struct { int **x; } Pair;", "**", unsupported_member_declarator);
  // N3096 §§6.7.2.1, 6.7.6.1–2 (#3542). The pointer is the
  // complete array element even if its pointee has no size.
  reject("struct R { int n; void *x[]; };", "[", unsupported_flexible_member);
  reject("struct R { void *x[0]; };", "0", invalid_object_array_bound);
  reject("struct R { void *x[n]; };", "n]", unsupported_member_array_bound);
  reject("struct R { void *x[1152921504606846976ULL]; };", "1152", object_array_bound_too_large);
  reject("struct R { int (*x)[2]; };", "(*", unsupported_member_declarator);
  reject("struct R { int (*x)(void); };", "(*", unsupported_member_declarator);
  reject("struct Key { const int *x; }; struct Key { int *x; };", "Key", incompatible_struct_definition, true);
  reject("struct Key { int *const x; }; struct Key { int *x; };", "Key", incompatible_struct_definition, true);
  reject("typedef struct { int x[0]; } Pair;", "0", invalid_object_array_bound);
  reject("typedef struct { int x[4611686018427387904ULL]; } Pair;", "4611", object_array_bound_too_large);
  reject("typedef struct { int x[2]; int x; } Pair;", "x", duplicate_member, true);
  reject("typedef struct { int x; char tail[]; } Pair;", "[", unsupported_flexible_member);
  reject("typedef struct { int x[n]; } Pair;", "n]", unsupported_member_array_bound);
  // #3770. Distinguish nonconstant syntax, constraints and missing delimiters.
  reject("typedef struct { int x[2 1]; } Pair;", "1]", unsupported_member_array_bound);
  reject("typedef struct { int x[2 + 1; int next; } Pair;", "; int next", expected_member_array_close);
  reject("typedef struct { int x[1 - 2]; } Pair;", "1 -", invalid_object_array_bound);
  reject("typedef struct { int x[2 - 2]; } Pair;", "2 -", invalid_object_array_bound);
  reject("struct R { char x[sizeof(int) - 5]; };", "sizeof", object_array_bound_too_large);
  reject("int width; struct R { char x[1 + width]; };", "width]", unsupported_member_array_bound);
  // #3860. An earlier enum does not make a later object or an undeclared name a constant.
  reject("enum { N = 4 }; int width; struct R { int x[N + width]; };", "width]", unsupported_member_array_bound);
  reject("enum { N = 4 }; struct R { int x[N + late]; }; enum { late };", "late]", unsupported_member_array_bound);
  reject("enum { N = 4 }; struct R { int x[N - 4]; };", "N -", invalid_object_array_bound);
  reject("enum { N = 4 }; struct R { int x[N - 5]; };", "N -", invalid_object_array_bound);
  reject("enum { N = 4 }; struct R { int x[N][2]; };", "[2]", unsupported_member_array_rank);
  reject("typedef struct { int x[2][3]; } Pair;", "[3]", unsupported_member_array_rank);
  reject("typedef struct { int x[2; } Pair;", "; }", expected_member_array_close);

  // Matching byte layout alone does not establish compatible definitions.
  for (const std::string_view later : {"int y; int x;", "int x; int z;", "int x;", "int x; unsigned int y;",
                                       "int x; const int y;"})
    reject(std::format("struct Key {{ int x; int y; }}; struct Key {{ {} }};", later),
           "Key", incompatible_struct_definition, true);
  reject("struct Key { char x[2]; int y; }; struct Key { char x[3]; int y; };",
         "Key", incompatible_struct_definition, true);
  reject("struct Key { int x; }; struct Key { int x; }; struct Key { short x; };",
         "Key", incompatible_struct_definition, true);

  // The Clang profile has a stricter record limit than its array limit.
  const auto check_limit = [&](std::string_view text, c23::TranslationUnitProblem expected) {
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, text, file);
    const auto result = c23::analyze_translation_unit(in, target, ast::Compatibility::clang, ast::seed(file),
                                                      item, input.region, &arena);
    const auto* problem = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
    check(input.diags.empty() && problem && *problem == expected, text);
  };
  // The immediate frontend check must also overlap fields. Each
  // member fits, but their sum would cross the Clang profile's limit.
  check_limit("typedef struct { char x[576460752303423488]; char y[576460752303423488]; } Big;",
              unsupported_record_layout);
  {
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session,
        "typedef union { char x[576460752303423488]; char y[576460752303423488]; } Big;", file);
    check(input.diags.empty() && c23::analyze_translation_unit(in, target, ast::Compatibility::clang, ast::seed(file),
                                                                item, input.region, &arena),
          "immediate record limits apply to the union's largest extent");
  }
  check_limit("typedef struct { char x[1152921504606846976]; } Big;", unsupported_record_layout);
  check_limit("typedef struct { char x[2305843009213693952]; } Big;", object_array_bound_too_large);

  // These valid declarations are outside the definition-only subset.
  reject("typedef struct { int x; } Pair; Pair object;", "Pair", unsupported_record_use);
  reject("typedef struct { int x; } Pair; Pair *object;", "Pair", unsupported_record_use);
  reject("typedef struct { int x; } Pair; Pair *make(void);", "Pair", unsupported_record_use);
  for (const std::string_view text : {"typedef struct { int x; } Pair; int read(Pair value);",
                                      "typedef struct { int x; } Pair; int read(Pair *value);",
                                      "typedef union Tag Pair; int read(Pair *value);"}) {
    pp::Session session(host, config);
    ast::Interners in;
    std::pmr::monotonic_buffer_resource arena;
    const auto input = pp::preprocess(session, text, file);
    const auto result = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                                      item, input.region, &arena);
    const auto* error = result ? nullptr : std::get_if<c23::PrototypeError>(&result.error().failure);
    check(input.diags.empty() && error && error->problem == c23::PrototypeProblem::unsupported_parameter_type &&
          result.error().at == ast::Loc{item, error->token} && !result.error().previous &&
          input.region.site(error->token).offset == text.rfind("Pair"), text);
  }
}

// #3837. N3096 §6.7.2.1. Adapt f4b95e990 and fe4c00ce9 to the shared
// field representation. Array suffixes belong to individual declarators.
void multiple_member_declarators() {
  constexpr auto file = "/c23-unit/member-list.c";
  constexpr ast::ItemId item{17};
  HeaderHost host;
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pp::Session session(host, config);
      ast::Interners in;
      std::pmr::monotonic_buffer_resource arena;
      const auto analyze = [&](const pp::Region& region) {
        return c23::analyze_translation_unit(in, *target, mode, ast::seed(file), item, region, &arena);
      };
      const auto array = [&](ast::QualType element, unsigned count) {
        return ast::array_of(in, *target, element, ast::int_value(in, *target, target->size_type, count));
      };
      enum class AliasUse { none, array_element, pointees };
      const auto equivalent = [&](std::string_view text, std::string_view split,
                                  const std::vector<std::string_view>& names,
                                  const std::vector<ast::QualType>& expected,
                                  const std::vector<ast::u64>& offsets, unsigned size, unsigned align,
                                  AliasUse alias = AliasUse::none) {
        const auto input = pp::preprocess(session, text, file);
        const auto unit = analyze(input.region);
        const auto control = pp::preprocess(session, split, file);
        const auto other = analyze(control.region);
        if (!input.diags.empty() || !control.diags.empty() || !unit || !other ||
            unit->records.size() != 1 || other->records.size() != 1) return false;
        const auto& record = unit->records.front();
        const auto& separate = other->records.front();
        if (record.type != separate.type || record.members.size() != names.size() ||
            separate.members.size() != names.size() || expected.size() != names.size()) return false;
        const sema::Types types(in, *target);
        std::vector<ast::Placed> placements;
        for (std::size_t index = 0; index < names.size(); ++index) {
          const auto& field = record.members[index];
          const auto& ref = separate.members[index];
          if (field.entity != ref.entity || field.type != ref.type || in.canonical(field.type) != expected[index] ||
              in.names.spelling(field.name) != names[index] || ref.name != field.name ||
              input.region.site(field.name_token).offset != text.find(names[index]) ||
              control.region.site(ref.name_token).offset != split.find(names[index])) return false;
          const auto placed = types.fixed_scalar_placement(field.type);
          if (!placed) return false;
          placements.push_back(*placed);
        }
        if (alias == AliasUse::array_element) {
          const auto flags = record.members[0].type;
          const auto probes = record.members[1].type;
          if (!in.types.is<ast::STypedef>(flags) || !in.types.is<ast::TArray>(probes) ||
              in.types.get<ast::TArray>(probes).elem != flags) return false;
        } else if (alias == AliasUse::pointees) {
          const auto base = record.members[1].type;
          if (!in.types.is<ast::STypedef>(base) || record.members[4].type != base) return false;
          for (const auto index : {2, 3}) {
            const auto pointer = record.members[index].type;
            if (!in.types.is<ast::TPointer>(pointer) || in.types.get<ast::TPointer>(pointer).pointee != base)
              return false;
          }
        }
        const auto id = in.types.get<ast::TClass>(record.type).entity;
        const auto layout = ast::record_layout({}, placements, false, true, std::to_underlying(id));
        return !layout.overflow && layout.size == size && layout.align == align && layout.offsets == offsets;
      };
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      const auto qualified = ast::with_cv(integer, ast::Cv::const_);
      check(equivalent("struct List { const int left[2], middle, right[3]; int end; };",
                       "struct List { const int left[2]; const int middle; const int right[3]; int end; };",
                       {"left", "middle", "right", "end"}, {array(qualified, 2), qualified, array(qualified, 3), integer},
                       {0, 8, 12, 24}, 28, 4), "only the type specifiers are shared across member declarators");
      check(equivalent("typedef struct { int first, second; } Pair;",
                       "typedef struct { int first; int second; } Pair;",
                       {"first", "second"}, {integer, integer}, {0, 4}, 8, 4),
            "a tagless typedef retains independent names and identities for both members");
      const auto word = ast::builtin(in, ast::Builtin::unsigned_int);
      for (const auto count : {2u, 3u}) {
        const auto policy = [&](std::string_view separator) {
          return std::format("typedef unsigned int Count; struct Policy {{ Count flags{} probes[{}]; char tag; }};",
                             separator, count);
        };
        check(equivalent(policy(","), policy("; Count"), {"flags", "probes", "tag"},
                         {word, array(word, count), ast::builtin(in, ast::Builtin::char_)},
                         {0, 4, 4 + 4 * count}, 8 + 4 * count, 4, AliasUse::array_element),
              "the typedef is written on both bases and only the array extent moves the tail");
      }
      // #3844, N3096 §§6.7.2.1 and 6.7.6.1. Adapt 59e5f51ef to the shared placement path.
      const auto pointer = ast::pointer_to(in, integer);
      check(equivalent("struct R { int a,*b; };", "struct R { int a; int *b; };",
                       {"a", "b"}, {integer, pointer}, {0, 8}, 16, 8) &&
            equivalent("struct R { int *a,b; };", "struct R { int *a; int b; };",
                       {"a", "b"}, {pointer, integer}, {0, 8}, 16, 8),
            "a written star derives only its own member pointer in either order");
      const auto byte = ast::builtin(in, ast::Builtin::unsigned_char);
      const auto grade = ast::builtin(in, ast::Builtin::unsigned_short, ast::Cv::const_volatile);
      const auto link = ast::pointer_to(in, grade);
      check(equivalent("typedef unsigned short Grade; struct Conveyor { unsigned char signal; "
                       "const volatile Grade cutoff, *const inbound, *volatile outbound, seal; "
                       "unsigned char final_code; };",
                       "typedef unsigned short Grade; struct Conveyor { unsigned char signal; "
                       "const volatile Grade cutoff; const volatile Grade *const inbound; "
                       "const volatile Grade *volatile outbound; const volatile Grade seal; "
                       "unsigned char final_code; };",
                       {"signal", "cutoff", "inbound", "outbound", "seal", "final_code"},
                       {byte, grade, ast::with_cv(link, ast::Cv::const_), ast::with_cv(link, ast::Cv::volatile_),
                        grade, byte}, {0, 2, 8, 16, 24, 26}, 32, 8, AliasUse::pointees),
            "each pointer keeps its own CV and the same qualified typedef as the scalar siblings");
      const auto bytes = ast::pointer_to(in, byte);
      check(equivalent("typedef unsigned char Octet; struct Buffers { Octet *base, *cursor, *limit, *mark; };",
                       "typedef unsigned char Octet; struct Buffers { Octet *base; Octet *cursor; "
                       "Octet *limit; Octet *mark; };",
                       {"base", "cursor", "limit", "mark"}, {bytes, bytes, bytes, bytes}, {0, 8, 16, 24}, 32, 8),
            "four pointer declarators have independent names and slots");
      // #4458. The star is part of the common type, not a per-field declarator.
      const auto action = ast::pointer_to(in, ast::function_type(in, integer, std::array{integer},
                                                                {.linkage = ast::LangLinkage::c}));
      check(equivalent("typedef int *Pointer; struct R { Pointer first, second; };",
                       "typedef int *Pointer; struct R { Pointer first; Pointer second; };",
                       {"first", "second"}, {pointer, pointer}, {0, 8}, 16, 8) &&
            equivalent("typedef int (*Action)(int); struct R { Action start, stop; };",
                       "typedef int (*Action)(int); struct R { Action start; Action stop; };",
                       {"start", "stop"}, {action, action}, {0, 8}, 16, 8),
            "preformed object and function pointer typedefs apply to every declarator");
      const auto reject = [&](std::string_view text, std::string_view marker, bool duplicate = false) {
        const auto input = pp::preprocess(session, text, file);
        const auto result = analyze(input.region);
        const auto* problem = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
        check(input.diags.empty() && !result && result.error().at.item == item &&
              input.region.site(result.error().at.offset).offset == text.rfind(marker) &&
              (!duplicate || (problem && *problem == c23::TranslationUnitProblem::duplicate_member &&
                              result.error().previous && result.error().previous->item == item &&
                              input.region.site(result.error().previous->offset).offset == text.find(marker))), text);
      };
      reject("typedef unsigned int Count; struct Policy { Count repeat,\n    repeat[2]; };", "repeat", true);
      reject("struct R { int first; int second, first; };", "first", true);
      reject("struct R { int a,; };", "; }");
      reject("typedef unsigned short Grade; struct Conveyor { const volatile Grade *const inbound,"
             "\n *volatile inbound; };", "inbound", true);
      // Valid C syntax beyond this direct declarator subset.
      reject("struct R { int a, *slots[2]; };", "[");
      reject("struct R { int *slots[2], a; };", ",");
      reject("struct R { int a, **p; };", "**");
      reject("struct R { int a, (*p)[2]; };", "(");
      reject("typedef int *Pointer; struct R { Pointer first, *second; };", "*second");
      reject("typedef int (*Action)(int); struct R { Action start, stop[2]; };", "[");
      reject("struct R { struct R *next, *prev; };", ",");
      reject("union R { int *p, *q; };", ",");
      reject("struct R { int a,b:2; };", ":");
      reject("struct R { int a:2,b; };", ",");
      reject("typedef union { int a,b; } R;", ",");
    }
  }
}

// #3770. N3096 §§6.6, 6.7.2.1 and 6.7.6.2. Adapt 7bd61da57 and
// 2ad6e8e3e with the active preprocessing target and an explicit source item.
void record_array_bounds() {
  constexpr auto file = "/c23-unit/member-bound.c";
  constexpr ast::ItemId item{17};
  HeaderHost host;
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin, &ast::wasm32_unknown}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pp::Session session(host, config);
      ast::Interners in;
      std::pmr::monotonic_buffer_resource arena;
      const auto analyze = [&](const pp::Region& region) {
        return c23::analyze_translation_unit(in, *target, mode, ast::seed(file), item, region, &arena);
      };
      const auto inspect = [&](std::string_view bound, unsigned count, std::string_view prefix = {})
          -> std::optional<ast::EntityId> {
        const auto text = std::format("{}struct Extent {{ int prefix; char reserve[{}]; char marker; }};", prefix, bound);
        const auto input = pp::preprocess(session, text, file);
        const auto unit = analyze(input.region);
        if (!input.diags.empty() || !unit || unit->records.size() != 1 ||
            unit->records.front().members.size() != 3) return std::nullopt;
        // #3860. N3096 §§6.6/7–8 and 6.7.6.2/1–4. The uses belong to the bound alone.
        if (!unit->assertion_enumerators.empty()) return std::nullopt;
        const auto& uses = unit->member_bound_enumerators;
        if (!bound.contains("Dictionary")) {
          if (!uses.empty()) return std::nullopt;
        } else {
          constexpr std::array names{"Dictionary", "Match"};
          if (uses.size() != names.size()) return std::nullopt;
          for (std::size_t index = 0; index < names.size(); ++index) {
            const auto [use, declaration] = uses[index];
            if (input.region.site(use).offset != text.rfind(names[index]) ||
                input.region.site(declaration).offset != text.find(names[index])) return std::nullopt;
          }
        }
        const auto& record = unit->records.front();
        const auto& field = record.members[1];
        const auto extent = ast::int_value(in, *target, target->size_type, count);
        if (field.type != ast::array_of(in, *target, ast::builtin(in, ast::Builtin::char_), extent) ||
            input.region.site(record.members[2].name_token).offset != text.find("marker")) return std::nullopt;
        const sema::Types types(in, *target);
        std::vector<ast::Placed> placements;
        for (const auto& member : record.members) {
          const auto placed = types.fixed_scalar_placement(member.type);
          if (!placed) return std::nullopt;
          placements.push_back(*placed);
        }
        const auto id = in.types.get<ast::TClass>(record.type).entity;
        const auto layout = ast::record_layout({}, placements, false, true, std::to_underlying(id));
        if (layout.overflow || layout.size != (4 + count + 1 + 3) / 4 * 4 || layout.align != 4 ||
            layout.offsets != std::vector<ast::u64>{0, 4, 4 + count}) return std::nullopt;
        return field.entity;
      };
      constexpr auto constants = "enum { Dictionary = 32768, Match = 258 }; ";
      if (target == &ast::wasm32_unknown) {
        const auto source = pp::preprocess(session, constants, file);
        const auto result = analyze(source.region);
        const auto* issue = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
        check(source.diags.empty() && issue && *issue == c23::TranslationUnitProblem::unsupported_enum_target &&
              source.region.site(result.error().at.offset).offset == 0,
              "the WebAssembly guard still diagnoses the enum declaration");
        check(inspect("33025", 33025).has_value(), "literal control remains available on WebAssembly");
      } else {
        const auto computed = inspect("Dictionary + Match - 1", 33025, constants);
        check(computed && computed == inspect("33025", 33025, constants),
              "a bound using two prior enumerators matches the literal member identity, type and padded layout");
      }
      const auto literal = inspect("16UL", 16);
      for (const auto bound : {"5 * sizeof(int) - (1 << 2)", "1 ? 16 : 7 / 0", "2 * sizeof(int[2])"})
        check(literal && inspect(bound, 16) == literal, bound);
      const unsigned count = 60 - 5 * target->pointer_size;
      const auto target_bound = inspect("15 * sizeof(int) - 5 * sizeof(void *)", count);
      check(target_bound && target_bound == inspect(std::to_string(count), count),
            "the same pointer-size expression produces the target-specific member type and layout");
      constexpr std::string_view divided = "struct R { int x[1 + (9 / 0)]; };";
      const auto bad = pp::preprocess(session, divided, file);
      const auto failure = analyze(bad.region);
      const auto* error = failure ? nullptr : std::get_if<c23::MemberArrayBoundEvaluationError>(&failure.error().failure);
      check(bad.diags.empty() && error && error->detail.contains("division by zero") &&
            failure.error().at.item == item && bad.region.site(failure.error().at.offset).offset == divided.find('9'),
            "a nested evaluation failure retains the source item and failing operand");
      if (target == &ast::wasm32_unknown) {
        constexpr std::string_view wide = "struct R { char x[1ULL << 32]; };";
        const auto source = pp::preprocess(session, wide, file);
        const auto result = analyze(source.region);
        const auto* issue = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
        check(source.diags.empty() && issue && *issue == c23::TranslationUnitProblem::object_array_bound_too_large &&
              result.error().at.item == item && source.region.site(result.error().at.offset).offset == wide.find("1ULL"),
              "an extent beyond size_t is rejected before narrowing on a 32-bit target");
      }
    }
  }
}

// N3096 §§6.6, 6.7.6.2 and 6.7.8. The extent belongs to the canonical
// array type. A repeated spelling introduces neither a new alias nor storage.
void fixed_array_typedefs() {
  using Problem = c23::TranslationUnitProblem;
  constexpr auto file = "/c23-unit/array-typedefs.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view source =
      "typedef unsigned short Width;\n"
      "typedef unsigned char Check[sizeof(Width) == 2 ? 2 : -1];\n"
      "typedef unsigned char Check[2ULL]; typedef unsigned char Check[1 ? 2 : 1 / 0];\n"
      "typedef Width Row[3]; typedef unsigned short Row[sizeof(Width) + 1];\n"
      "typedef int A[2], B; typedef int B, A[2];\n"
      "typedef int *Ptr, Middle[sizeof(A) / sizeof(B) + 1], *Other, Last[sizeof(Middle) / sizeof(B)];\n";
  HeaderHost host;
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin, &ast::wasm32_unknown}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pp::Session session(host, config);
      ast::Interners in;
      std::pmr::monotonic_buffer_resource arena;
      const auto analyze = [&](const pp::Region& region) {
        return c23::analyze_translation_unit(in, *target, mode, ast::seed(file), item, region, &arena);
      };
      const auto input = pp::preprocess(session, source, file);
      const auto tu = analyze(input.region);
      check(input.diags.empty() && tu && tu->objects.empty() && tu->functions.empty() &&
            tu->static_assertions.empty() && tu->standalone_aliases.size() == 5, source);
      if (tu && tu->standalone_aliases.size() == 5) {
        const sema::Types types(in, *target);
        const auto verify = [&](const auto& alias, std::string_view name, ast::Builtin element,
                                ast::u32 count, ast::u64 bytes) {
          const auto elem = ast::builtin(in, element);
          const auto bound = ast::int_value(in, *target, target->size_type, count);
          const auto canonical = in.canonical(alias.type);
          check(in.names.spelling(alias.name) == name && input.region.site(alias.first_token).offset == source.find(name) &&
                in.types.is<ast::STypedef>(alias.type) && in.types.get<ast::STypedef>(alias.type).alias == alias.entity &&
                canonical == ast::array_of(in, *target, elem, bound), name);
          const auto array = types.rec(canonical);
          check(array.kind == sema::TypeKind::array && array.inner == elem && array.bound_value == bound &&
                array.bound == count, name);
          if (array.kind != sema::TypeKind::array) return;
          const auto layout = sema::scalar_placement(*target, types.rec(array.inner));
          check(layout && ast::array_placed(*layout, array.bound, ast::ptrdiff_max_bytes(*target)).size == bytes, name);
        };
        verify(tu->standalone_aliases[0], "Check", ast::Builtin::unsigned_char, 2, 2);
        verify(tu->standalone_aliases[1], "Row", ast::Builtin::unsigned_short, 3, 6);
        verify(tu->standalone_aliases[2], "A", ast::Builtin::int_, 2, 8);
        verify(tu->standalone_aliases[3], "Middle", ast::Builtin::int_, 3, 12);
        verify(tu->standalone_aliases[4], "Last", ast::Builtin::int_, 3, 12);
        check(tu->standalone_aliases[0].entity != tu->standalone_aliases[1].entity, "each array name owns its type synonym");
      }

      constexpr std::string_view named = "typedef volatile int A[3];";
      const auto declaration = pp::preprocess(session, named, file);
      const auto alias_only = analyze(declaration.region);
      const auto element = ast::with_cv(ast::builtin(in, ast::Builtin::int_), ast::Cv::volatile_);
      const auto three = ast::int_value(in, *target, target->size_type, 3);
      check(declaration.diags.empty() && alias_only && alias_only->objects.empty() &&
            alias_only->standalone_aliases.size() == 1 && in.names.spelling(alias_only->standalone_aliases[0].name) == "A" &&
            in.canonical(alias_only->standalone_aliases[0].type) == ast::array_of(in, *target, element, three), named);

      const auto layout_text = std::format(
          "typedef long Row[3]; static_assert(sizeof(const Row) == {}); "
          "int bytes(Row values) {{ return sizeof(values); }}", 3 * (*target)[ast::Builtin::long_].size);
      const auto layout_input = pp::preprocess(session, layout_text, file);
      const auto layout = analyze(layout_input.region);
      check(layout_input.diags.empty() && layout && layout->static_assertions.size() == 1 &&
            layout->functions.size() == 1 && layout->functions.front().definition, layout_text);
      if (layout && layout->functions.size() == 1 && layout->functions.front().definition) {
        const auto result = returned_expression(in, *layout->functions.front().definition);
        const auto size = ast::int_value(in, *target, target->size_type, target->pointer_size);
        const auto literal = in.ast.is<ast::ImplicitConversion>(result)
            ? in.ast.get<ast::ImplicitConversion>(result).operand.id : result;
        check(in.ast.is<ast::Literal>(literal) && in.ast.get<ast::Literal>(literal).value == size,
              "sizeof on the adjusted parameter uses the target pointer size");
      }

      constexpr std::string_view rows =
          "typedef int Row[3]; static_assert(sizeof(Row *) == sizeof(int (*)[3])); "
          "static_assert(sizeof(int *[3]) == 3 * sizeof(const int (*const)[2][1 + 2])); "
          "int extent[sizeof(Row *)];";
      const auto pointers = pp::preprocess(session, rows, file);
      const auto sizes = analyze(pointers.region);
      const auto bytes = ast::int_value(in, *target, target->size_type, target->pointer_size);
      check(pointers.diags.empty() && sizes && sizes->static_assertions.size() == 2 &&
            sizes->objects.size() == 1 &&
            sizes->objects[0].type == ast::array_of(in, *target, ast::builtin(in, ast::Builtin::int_), bytes), rows);

      // The last representable extent depends on the actual element size.
      const auto bits = target == &ast::wasm32_unknown ? 31 : mode == ast::Compatibility::clang ? 61 : 63;
      const auto last_int = ((ast::u64{1} << bits) - 1) / 4;
      for (const auto count : {last_int, last_int + 1, (ast::u64{1} << 62) + 3}) {
        const auto text = std::format("extern int wide[{}ULL + 1];", count - 1);
        const auto wide = pp::preprocess(session, text, file);
        const auto result = analyze(wide.region);
        if (count == last_int) {
          const auto size = ast::int_value(in, *target, ast::builtin(in, target->size_type), ast::Bits128{count, 0});
          check(wide.diags.empty() && result && result->objects.size() == 1 &&
                result->objects.front().type == ast::array_of(in, *target, ast::builtin(in, ast::Builtin::int_), size),
                text);
        } else {
          const auto* problem = result ? nullptr : std::get_if<Problem>(&result.error().failure);
          check(wide.diags.empty() && problem && *problem == Problem::object_array_bound_too_large &&
                wide.region.site(result.error().at.offset).offset == text.find('[') + 1, text);
        }
      }
      const auto last = ((ast::u64{1} << bits) - 1) / 2;
      for (const auto count : {last, last + 1, ast::u64{1} << 63}) {
        const auto text = std::format("typedef unsigned short Large[{}ULL];", count);
        const auto limit = pp::preprocess(session, text, file);
        const auto result = analyze(limit.region);
        if (count == last) {
          check(limit.diags.empty() && result && result->standalone_aliases.size() == 1, text);
        } else {
          const auto* problem = result ? nullptr : std::get_if<Problem>(&result.error().failure);
          check(limit.diags.empty() && problem && *problem == Problem::array_typedef_bound_too_large &&
                limit.region.site(result.error().at.offset).offset == text.find('[') + 1, text);
        }
      }
    }
  }
}

// N3096 §§6.7.2.2/5–7,15 and 6.7.2.3/1–6 (#3633), adapted from 65c9a2c5b.
void file_scope_fixed_enums(const ast::Target& target) {
  HeaderHost host;
  ast::Interners in;
  constexpr ast::ItemId item{1};
  const auto owner = ast::seed("/c23-unit/fixed-enum.c");
  const auto base = ast::builtin(in, ast::Builtin::unsigned_short);
  const auto boolean = ast::builtin(in, ast::Builtin::bool_);
  constexpr std::string_view valid =
      "#define BASE volatile unsigned short int\n"
      "typedef int Reading;\n"
      "enum Reading : const unsigned short;\n"
      "enum Reading : BASE;\n"
      "enum Snapshot : unsigned short;\n"
      "enum Ready : bool;\n";
  struct RejectedEnum {
    std::string_view source;
    ast::u32 at;
    std::optional<ast::u32> previous;
    std::string_view diagnostic;
  };
  constexpr std::string_view tag_conflict = "a C tag is used with a different tag kind";
  constexpr std::string_view base_conflict = "incompatible underlying type in a C fixed enum redeclaration";
  constexpr std::string_view invalid_base = "C fixed enum underlying type must be an integer type other than an enum or _BitInt";
  constexpr std::string_view unsupported_declarator = "only standalone C fixed enum declarations are supported";
  constexpr std::array rejected{
      RejectedEnum{"enum Reading : unsigned short; enum Reading : short;", 7, 1, base_conflict},
      RejectedEnum{"enum Reading : unsigned short; enum Reading : unsigned int;", 7, 1, base_conflict},
      RejectedEnum{"struct Reading; enum Reading : unsigned short;", 4, 1, tag_conflict},
      RejectedEnum{"enum Reading : unsigned short; struct Reading;", 7, 1, tag_conflict},
      RejectedEnum{"enum Reading : unsigned short; struct Reading { int v; };", 7, 1, tag_conflict},
      RejectedEnum{"enum Reading : unsigned short; union Reading;", 7, 1, tag_conflict},
      RejectedEnum{"enum Reading : unsigned short; struct Container { struct Reading *v; };", 10, 1, tag_conflict},
      RejectedEnum{"struct Container { struct Reading *v; }; enum Reading : unsigned short;", 11, 4, tag_conflict},
      RejectedEnum{"enum Reading : unsigned short; typedef struct Reading *Alias;", 8, 1, tag_conflict},
      RejectedEnum{"enum Reading : unsigned short; struct Reading *read(void);", 7, 1, tag_conflict},
      RejectedEnum{"enum Reading : unsigned short; int read(struct Reading *v);", 10, 1, tag_conflict},
      RejectedEnum{"typedef int Base; enum Reading : Base;", 7, {}, "unsupported C fixed enum underlying type specifier"},
      RejectedEnum{"enum Reading : double;", 3, {}, invalid_base},
      RejectedEnum{"enum Reading : unsigned _BitInt(10);", 4, {}, invalid_base},
      RejectedEnum{"enum Base : unsigned short; enum Reading : enum Base;", 9, {}, invalid_base},
      RejectedEnum{"enum Reading : unsigned short value;", 5, {}, unsupported_declarator},
  };
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, owner, item, region, &arena);
    };
    const auto input = pp::preprocess(session, valid, "/c23-unit/fixed-enum.c");
    const auto result = analyze(input.region);
    check(input.diags.empty() && result && result->enums.size() == 3 && result->objects.empty() &&
          result->functions.empty() && result->records.empty(), "publish one opaque enum and its two distinct peers");
    if (result && result->enums.size() == 3) {
      const auto& reading = result->enums[0];
      const auto& snapshot = result->enums[1];
      const auto& ready = result->enums[2];
      check(in.types.is<ast::TEnum>(reading.type) && in.types.is<ast::TEnum>(snapshot.type) &&
            !in.same_type(reading.type, base) && !in.same_type(reading.type, snapshot.type) &&
            reading.record.underlying == base && snapshot.record.underlying == base && ready.record.underlying == boolean &&
            reading.enum_token == 4 && reading.tag_token == 5 && reading.record.fixed && !reading.record.defined &&
            !reading.record.scoped && reading.record.enumerators.empty() && reading.sources.empty(),
            "retain distinct fixed types, unqualified compatible bases and the first named declaration without enumerators");
    }
    const auto widths = pp::preprocess(session,
        "int Flag; enum Flag : unsigned char volatile; enum Flag : const unsigned char; enum Wide : long long;",
        "/c23-unit/fixed-widths.c");
    const auto resolved = analyze(widths.region);
    check(widths.diags.empty() && resolved && resolved->objects.size() == 1 && resolved->enums.size() == 2 &&
          resolved->enums[0].record.underlying == ast::builtin(in, ast::Builtin::unsigned_char) &&
          resolved->enums[1].record.underlying == ast::builtin(in, ast::Builtin::long_long),
          "an ordinary object shares a tag spelling and both CV positions normalize to the byte base");
    for (const auto& specimen : rejected) {
      const auto processed = pp::preprocess(session, specimen.source, "/c23-unit/fixed-enum-invalid.c");
      const auto failure = analyze(processed.region);
      const auto previous = specimen.previous.transform([&](ast::u32 token) { return ast::Loc{item, token}; });
      check(processed.diags.empty() && !failure && failure.error().at == ast::Loc{item, specimen.at} &&
            failure.error().previous == previous && c23::describe(failure.error().failure) == specimen.diagnostic,
            std::format("fixed enum failure has the correct source and previous tag: {}", specimen.source));
    }
    // #3838. N3096 §§6.3.1.3/2, 6.7.2.2/3,11,15 and 6.7.2.3/6.
    // Check the original ICE separately from the declared enum type and stored value.
    constexpr auto definitions = "/c23-unit/fixed-definitions.c";
    constexpr std::string_view text =
        "enum Reading : unsigned short;\n"
        "enum Reading : unsigned short { Ready = 1 };\n"
        "enum Reading : unsigned short int;\n"
        "enum Level : unsigned char { first, low = 127 * 2, high, reset = (unsigned char)-1, };\n"
        "enum Offset : signed char { minimum = -128, next, maximum = 127 };\n"
        "enum Limit : unsigned long long { wide = 18446744073709551615ULL };\n"
        "enum Switch : bool { off, on };\n";
    const auto body = pp::preprocess(session, text, definitions);
    const auto completed = analyze(body.region);
    if (target.is_wasm()) {
      const auto* problem = completed ? nullptr : std::get_if<c23::TranslationUnitProblem>(&completed.error().failure);
      check(body.diags.empty() && problem && *problem == c23::TranslationUnitProblem::unsupported_enum_target &&
            body.region.site(completed.error().at.offset).offset == text.find("enum Reading", 1),
            "the opaque declaration is valid but the fixed enum definition needs a native target");
      continue;
    }
    check(body.diags.empty() && completed && completed->enums.size() == 5 &&
          completed->objects.empty() && completed->functions.empty(),
          "one nominal definition completes the prior tag and survives a later matching declaration");
    if (completed && completed->enums.size() == 5) {
      const auto& reading = completed->enums[0];
      const auto& level = completed->enums[1];
      const auto& offset = completed->enums[2];
      const auto& limit = completed->enums[3];
      const auto& flag = completed->enums[4];
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      const auto byte = ast::builtin(in, ast::Builtin::unsigned_char);
      const auto small = ast::builtin(in, ast::Builtin::signed_char);
      const auto wide = ast::builtin(in, ast::Builtin::unsigned_long_long);
      check(result && !result->enums.empty() && reading.type == result->enums.front().type &&
            reading.enum_token == 0 && reading.tag_token == 1 && reading.definition_token &&
            body.region.site(*reading.definition_token).offset == text.find("Reading", text.find('\n')) &&
            reading.record.underlying == base && level.record.underlying == byte &&
            offset.record.underlying == small && limit.record.underlying == wide && flag.record.underlying == boolean,
            "keep the original tag, defining tag and independently selected underlying types");
      const auto member = [&](const c23::FileScopeEnum& e, std::size_t index, std::string_view name,
                              ast::ConstId value, ast::ConstId initializer = ast::ConstId::none) {
        if (!e.record.fixed || !e.record.defined || e.record.scoped || e.record.promotion ||
            e.sources.size() != e.record.enumerators.size() || index >= e.sources.size()) return false;
        const auto& source = e.sources[index];
        const auto& stored = e.record.enumerators[index];
        return source.type == e.type && source.initializer == initializer && source.value == value &&
               stored.value == value && in.names.spelling(stored.name) == name &&
               e.definition_token &&
               body.region.site(source.token).offset == text.find(name, body.region.site(*e.definition_token).offset);
      };
      check(member(reading, 0, "Ready", ast::int_value(in, target, base, 1), ast::int_value(in, target, integer, 1)) &&
            member(level, 0, "first", ast::int_value(in, target, byte, 0)) &&
            member(level, 1, "low", ast::int_value(in, target, byte, 254), ast::int_value(in, target, integer, 254)) &&
            member(level, 2, "high", ast::int_value(in, target, byte, 255)) &&
            member(level, 3, "reset", ast::int_value(in, target, byte, 255), ast::int_value(in, target, byte, 255)),
            "ordered nominal enumerators preserve implicit, computed and explicitly converted values");
      const auto largest = ast::int_value(in, target, wide, ast::Bits128{std::numeric_limits<ast::u64>::max(), 0});
      check(member(offset, 0, "minimum", ast::int_value(in, target, small, -128), ast::int_value(in, target, integer, -128)) &&
            member(offset, 1, "next", ast::int_value(in, target, small, -127)) &&
            member(offset, 2, "maximum", ast::int_value(in, target, small, 127), ast::int_value(in, target, integer, 127)) &&
            member(limit, 0, "wide", largest, largest) && member(flag, 0, "off", ast::int_value(in, target, boolean, 0)) &&
            member(flag, 1, "on", ast::int_value(in, target, boolean, 1)),
            "signed, full-width unsigned and boolean endpoints are representable");
    }
    using Problem = c23::TranslationUnitProblem;
    const auto reject = [&](std::string_view code, c23::TranslationUnitProblem expected, std::string_view marker,
                            std::string_view prior = {}) {
      const auto tokens = pp::preprocess(session, code, definitions);
      const auto bad = analyze(tokens.region);
      const auto* problem = bad ? nullptr : std::get_if<c23::TranslationUnitProblem>(&bad.error().failure);
      check(tokens.diags.empty() && problem && *problem == expected && bad.error().at.item == item &&
            tokens.region.site(bad.error().at.offset).offset == code.rfind(marker) &&
            bad.error().previous.has_value() == !prior.empty() &&
            (prior.empty() || (bad.error().previous->item == item &&
                               tokens.region.site(bad.error().previous->offset).offset == code.find(prior))), code);
    };
    reject("enum Band : unsigned char { low = -1 };", Problem::fixed_enumerator_out_of_range, "-1");
    reject("enum Band : unsigned char { low = 255 + 1 };", Problem::fixed_enumerator_out_of_range, "255");
    reject("enum Band : signed char { low = -129 };", Problem::fixed_enumerator_out_of_range, "-129");
    reject("enum Band : signed char { low = 128U };", Problem::fixed_enumerator_out_of_range, "128U");
    reject("enum Band : bool { low = 2 };", Problem::fixed_enumerator_out_of_range, "2");
    reject("enum Band : unsigned char { low = 255, high };", Problem::fixed_enumerator_successor_overflow, "high", "low");
    reject("enum Band : bool { off, on, extra };", Problem::fixed_enumerator_successor_overflow, "extra", "on");
    reject("enum Band : unsigned long long { full = 18446744073709551615ULL, next };",
           Problem::fixed_enumerator_successor_overflow, "next", "full");
    reject("enum Band : int { low, low };", Problem::enumerator_name_conflict, "low", "low");
    reject("typedef int low; enum Band : int { low };", Problem::enumerator_name_conflict, "low", "low");
    reject("enum Band : int; enum Band : int { low }; enum Band : int { low };",
           Problem::duplicate_fixed_enum_definition, "Band", "Band : int {");
    reject("enum Band : int; enum Band : unsigned int { low };", Problem::incompatible_fixed_enum_base, "Band", "Band");
    reject("enum Band : int { low, high = low };", Problem::unsupported_fixed_enumerator_use, "low");
    reject("enum Band : int { low }; enum { high = low };", Problem::unsupported_fixed_enumerator_use, "low");
    constexpr std::string_view observer = "enum Band : int { low }; static_assert(low == 0);";
    const auto tokens = pp::preprocess(session, observer, definitions);
    const auto observed = analyze(tokens.region);
    const auto* issue = observed ? nullptr : std::get_if<c23::StaticAssertionError>(&observed.error().failure);
    check(tokens.diags.empty() && issue && issue->kind == c23::StaticAssertionError::Kind::unsupported &&
          tokens.region.site(observed.error().at.offset).offset == observer.rfind("low"),
          "a fixed enumerator cannot silently become an ordinary int in a later assertion");
  }
}

// #3834. N3096 §§6.2.1/7, 6.2.3, 6.7/3, 6.7.2.2, 6.7.2.3 and 6.7.8.
// Adapt 7b41c9029 to the common alias declaration anchors.
void file_scope_enum_typedefs(const ast::Target& target) {
  using enum c23::TranslationUnitProblem;
  constexpr auto path = "/c23-unit/enum-typedefs.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view source =
      "struct Reading { int marker; };\n"
      "typedef enum { Low = -1, High } Reading;\n"
      "typedef Reading Reading; typedef Reading View; typedef View Reading;\n"
      "typedef enum { Start = -1, End } Other;\n"
      "static_assert(Low == -1 && High == 0 && Start == -1 && End == 0);\n";
  struct Rejected {
    std::string_view source;
    c23::TranslationUnitProblem problem;
    std::string_view anchor;
    std::string_view prior;
  };
  constexpr std::array invalid{
      Rejected{"typedef enum { A0, A1 } Choice; typedef enum { B0, B1 } Choice;",
               conflicting_typedef_type, "Choice", "Choice"},
      Rejected{"typedef enum { Low = -1, High } Choice; typedef int Choice;",
               conflicting_typedef_type, "Choice", "Choice"},
      Rejected{"typedef int Choice; typedef enum { Low = -1, High } Choice;",
               conflicting_typedef_type, "Choice", "Choice"},
      Rejected{"typedef enum { Zero, One } Choice; typedef unsigned int Choice;",
               conflicting_typedef_type, "Choice", "Choice"},
      Rejected{"typedef enum { A } Choice; typedef Choice Other; typedef enum { B } Other;",
               conflicting_typedef_type, "Other", "Other"},
      Rejected{"typedef enum { Choice } Choice;", enumerator_name_conflict, "Choice", "Choice"},
      Rejected{"int Choice(void); typedef enum { Low } Choice;", ordinary_name_conflict, "Choice", "Choice"},
      Rejected{"extern int Choice; typedef enum { Low } Choice;", object_name_conflict, "Choice", "Choice"},
      Rejected{"typedef enum { A, B = sizeof(Choice) } Choice;", invalid_enumerator_value, "Choice)", ""},
      Rejected{"typedef enum { A } *Derived;", unsupported_enum_declarator, "*", ""},
      Rejected{"typedef enum { A } One, Two;", unsupported_enum_declarator, ",", ""},
      Rejected{"enum { A } object;", unsupported_enum_declarator, "object", ""},
  };
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    ast::Interners in;
    HeaderHost host;
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, ast::seed(path), item, region, &arena);
    };
    const auto input = pp::preprocess(session, source, path);
    const auto result = analyze(input.region);
    check(input.diags.empty() && result && result->enums.size() == 2 && result->standalone_aliases.size() == 3 &&
          result->records.size() == 1 && result->static_assertions.size() == 1 &&
          result->functions.empty() && result->objects.empty(),
          "bare anonymous enum typedefs publish aliases and maintain their enumerator names");
    if (result && result->enums.size() == 2 && result->standalone_aliases.size() == 3) {
      const auto& first = result->enums[0];
      const auto& other = result->enums[1];
      const auto& reading = result->standalone_aliases[0];
      const auto& view = result->standalone_aliases[1];
      const auto& alternate = result->standalone_aliases[2];
      const auto int_type = ast::builtin(in, ast::Builtin::int_);
      check(!first.tag_token && !other.tag_token && first.type != other.type &&
            first.record.underlying == int_type && other.record.underlying == int_type &&
            !in.same_type(reading.type, int_type) && in.same_type(reading.type, first.type) &&
            in.same_type(view.type, first.type) && in.same_type(alternate.type, other.type),
            "reuse each nominal enum across aliases, distinct from its compatible integer and other enums");
      check(first.sources.size() == 2 && first.sources[0].value == ast::int_value(in, target, int_type, -1) &&
            first.sources[1].value == ast::int_value(in, target, int_type, 0) &&
            result->assertion_enumerators.size() == 4 &&
            result->assertion_enumerators[0].second == first.sources[0].token &&
            result->assertion_enumerators[1].second == first.sources[1].token,
            "publishing the typedef leaves the signed enumerator values and ordinary lookup intact");
      check(in.types.is<ast::STypedef>(reading.type) && in.types.is<ast::STypedef>(view.type) &&
            in.types.get<ast::STypedef>(view.type).type == reading.type &&
            input.region.site(reading.first_token).offset == source.find("Reading;", source.find("typedef enum")) &&
            input.region.site(view.first_token).offset == source.find("View;"),
            "retain the synonym spelling and both independent typedef declaration anchors");
    }
    // #3855. N3096 §§6.7.2.1, 6.7.2.2/12,14, 6.7.2.3/1,5,9 and 6.7.8/3.
    // Check the types before layout (b6a53171e and 01e77ed26).
    const std::string aliases =
        "typedef enum { jammed = -2, ready = 1 } Status;\n"
        "typedef Status View;\n"
        "typedef enum { queued, running = 4 } Mode;\n";
    const auto panel = aliases +
        "struct Panel { char head; const volatile View state; Mode mode; char tail; };\n"
        "struct Panel { char head; volatile const Status state; Mode mode; char tail; };\n"
        "typedef struct { Status state; Mode const mode; } Indicator;\n";
    const auto fields = pp::preprocess(session, panel, path);
    const auto inspect = [&] {
      const auto unit = analyze(fields.region);
      if (!fields.diags.empty() || !unit || unit->enums.size() != 2 || unit->standalone_aliases.size() != 3 ||
          unit->records.size() != 2 || unit->records[0].members.size() != 4 ||
          unit->records[1].members.size() != 2) return false;
      const auto& status = unit->enums[0];
      const auto& phase = unit->enums[1];
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      check(in.types.is<ast::TEnum>(status.type) && in.types.is<ast::TEnum>(phase.type) && status.type != phase.type &&
            status.record.underlying == integer && phase.record.underlying == ast::builtin(in, ast::Builtin::unsigned_int) &&
            status.sources.size() == 2 && phase.sources.size() == 2 &&
            status.sources.front().value == ast::int_value(in, target, integer, -2) &&
            phase.sources.back().value == ast::int_value(in, target, integer, 4),
            "a compatible unsigned representation still has int source constants");
      const auto& named = unit->records[0].members;
      const auto& tagless = unit->records[1].members;
      const auto written = [&](const auto& field, unsigned alias, ast::QualType canonical, std::string_view marker) {
        return in.types.is<ast::STypedef>(field.type) &&
               in.types.get<ast::STypedef>(field.type).alias == unit->standalone_aliases[alias].entity &&
               in.canonical(field.type) == canonical &&
               fields.region.site(field.name_token).offset == panel.find(marker);
      };
      return written(named[1], 1, in.qualified(status.type, ast::Cv::const_volatile), "state;") &&
             written(named[2], 2, phase.type, "mode;") &&
             written(tagless[0], 0, status.type, "state; Mode const") &&
             written(tagless[1], 2, in.qualified(phase.type, ast::Cv::const_), "mode; } Indicator") &&
             named[1].entity != tagless[0].entity && named[2].entity != tagless[1].entity;
    };
    check(inspect(), "each member retains its identifier, typedef and qualified enum across a compatible repeat");
    const auto conflict = [&](const std::string& text, c23::TranslationUnitProblem expected, std::string_view marker) {
      const auto tokens = pp::preprocess(session, text, path);
      const auto failed = analyze(tokens.region);
      const auto* problem = failed ? nullptr : std::get_if<c23::TranslationUnitProblem>(&failed.error().failure);
      check(tokens.diags.empty() && problem && *problem == expected && failed.error().at.item == item &&
            tokens.region.site(failed.error().at.offset).offset == text.rfind(marker) &&
            failed.error().previous && failed.error().previous->item == item &&
            tokens.region.site(failed.error().previous->offset).offset == text.find(marker), text);
    };
    conflict(aliases + "struct Pair { Status entry; volatile View entry; };", duplicate_member, "entry");
    const auto repeated = aliases + "typedef enum { low = -2, high = 1 } Other;\nstruct Slot { Status value; };\n";
    for (const auto replacement : {"Other", "int", "const Status"})
      conflict(repeated + "struct Slot { " + replacement + " value; };", incompatible_struct_definition, "Slot");
    // Valid C forms outside the single ordinary field subset.
    for (const auto declaration : {"struct R { Status values[2]; };", "struct R { Status *next; };",
                                   "struct R { Status first, second; };", "union R { Status value; };",
                                   "struct R { enum { idle } value; };"}) {
      const auto text = aliases + declaration;
      const auto tokens = pp::preprocess(session, text, path);
      check(tokens.diags.empty() && !analyze(tokens.region), text);
    }
    // #3852. N3096 §§6.2.1, 6.5.3.4, 6.5.15 and 6.7.6.3. A direct enum
    // reaches the bound guard. Derived forms stop at the first written star.
    for (const auto declaration : {"int f(E *p, int a[sizeof(1 ? *p : 0)]);",
                                   "int f(E *p[], int a[sizeof(1 ? **p : 0)]);",
                                   "int f(E p, int a[sizeof(1 ? p : 0)]);"}) {
      const auto suffix = std::format(" {}", declaration);
      const auto control = "typedef int E;" + suffix;
      const auto ordinary = pp::preprocess(session, control, path);
      check(ordinary.diags.empty() && analyze(ordinary.region).has_value(), control);
      const auto deferred = "typedef enum { A } E;" + suffix;
      const auto tokens = pp::preprocess(session, deferred, path);
      const auto parsed = analyze(tokens.region);
      const auto* error = parsed ? nullptr : std::get_if<c23::PrototypeError>(&parsed.error().failure);
      const bool pointer = deferred.contains('*');
      const auto expected = pointer ? c23::PrototypeProblem::unsupported_parameter_declarator
                                    : c23::PrototypeProblem::unsupported_array_bound;
      check(tokens.diags.empty() && error && error->problem == expected && parsed.error().at.item == item &&
            tokens.region.site(parsed.error().at.offset).offset == deferred.find(pointer ? "*" : "sizeof") &&
            (!pointer || (parsed.error().previous && parsed.error().previous->item == item &&
                          tokens.region.site(parsed.error().previous->offset).offset == deferred.find("E;"))), deferred);
    }
    constexpr std::string_view shadow =
        "typedef enum { A } E; int f(int *E, int a[sizeof(1 ? *E : 0)]); typedef E Again;";
    const auto shadowed = pp::preprocess(session, shadow, path);
    const auto recovered = analyze(shadowed.region);
    check(shadowed.diags.empty() && recovered && recovered->standalone_aliases.size() == 2 &&
          in.same_type(recovered->standalone_aliases.front().type, recovered->standalone_aliases.back().type),
          "an ordinary pointer parameter hides the enum alias only until the end of the prototype");
    for (const auto& [text, expected, anchor, first] : invalid) {
      const auto input = pp::preprocess(session, text, path);
      const auto result = analyze(input.region);
      const auto* error = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
      check(input.diags.empty() && error && *error == expected && result.error().at.item == item &&
            input.region.site(result.error().at.offset).offset == text.rfind(anchor), text);
      check(error && (first.empty() ? !result.error().previous
                                    : result.error().previous && result.error().previous->item == item &&
                                      input.region.site(result.error().previous->offset).offset == text.find(first)),
            "a prior ordinary declaration points to its original typedef, enum member, function or object");
    }
  }
}

// N3096 §§6.2.1/7, 6.7.2.2/9–14 and 6.7.2.3/9 (#3582). Adapt
// 811efcdbd to the declaration-only subset without requiring tag support.
void anonymous_enum_definitions() {
  using enum c23::TranslationUnitProblem;
  constexpr auto file = "/c23-unit/anonymous-enums.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view text =
      "#define FIRST_MEMBER Harbor\n"
      "enum { FIRST_MEMBER, Next, Limit = 2147483647, Reset = +4U, Copy = 4, Wrapped = -18446744073709551615ULL, };\n"
      "enum { Low = -2147483648L, AboveLow, Neutral = -0 };\n"
      "enum { Last = 2147483647 }; enum { Other = 2147483647 };\n";
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &ast::x86_64_linux;
  const auto& target = *config.target;
  pp::Session session(host, config);
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
  };
  const auto input = pp::preprocess(session, text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->enums.size() == 4 && unit->objects.empty() && unit->functions.empty(),
        "standalone enum definitions introduce no objects or functions");
  if (unit && unit->enums.size() == 4) {
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto positive = ast::builtin(in, ast::Builtin::unsigned_int);
    std::vector<ast::QualType> types;
    const auto members = [&](const c23::FileScopeEnum& e, ast::QualType compatible,
                             std::initializer_list<std::int64_t> values) {
      check(in.types.is<ast::TEnum>(e.type) && std::ranges::find(types, e.type) == types.end() &&
            e.record.defined && !e.record.scoped && !e.record.fixed &&
            e.record.underlying == compatible && e.record.promotion == compatible,
            "each nominal enum has an independent compatible object type and promotion");
      types.push_back(e.type);
      if (e.sources.size() != values.size() || e.record.enumerators.size() != values.size()) {
        check(false, "keep all enum constants in declaration order");
        return;
      }
      std::size_t index = 0;
      for (const auto value : values) {
        const auto& written = e.sources[index];
        const auto& member = e.record.enumerators[index++];
        check(written.value == ast::int_value(in, target, integer, value) &&
              member.value == ast::int_value(in, target, compatible, value) &&
              input.region.spelling(input.region.tokens[written.token]) == in.names.spelling(member.name),
              "keep int source constants distinct from layout-typed values at their own tokens");
      }
    };
    members(unit->enums[0], positive, {0, 1, 2147483647, 4, 4, 1});
    members(unit->enums[1], integer, {-2147483648LL, -2147483647LL, 0});
    members(unit->enums[2], positive, {2147483647});
    members(unit->enums[3], positive, {2147483647});
  }
  const auto identities = [&](std::string_view unrelated) {
    ast::Interners fresh;
    (void)fresh.names.intern(unrelated);
    const auto parsed = c23::analyze_translation_unit(fresh, target, ast::Compatibility::spec, ast::seed(file),
                                                      item, input.region, &arena);
    std::vector<ast::Fp128> ids;
    if (!parsed) return ids;
    for (const auto& e : parsed->enums) {
      if (!fresh.types.is<ast::TEnum>(e.type)) return ids;
      ids.push_back(fresh.entities.fp(fresh.types.get<ast::TEnum>(e.type).entity));
      for (const auto& member : e.record.enumerators) ids.push_back(fresh.entities.fp(member.entity));
    }
    return ids;
  };
  const auto before = identities("unrelated_left");
  check(before.size() == 15 && before == identities("unrelated_right"),
        "the first interned name cannot affect anonymous enum or enumerator identities");
  const auto reject = [&](std::string_view code, std::string_view token, c23::TranslationUnitProblem expected) {
    const auto bad = pp::preprocess(session, code, file);
    const auto result = analyze(bad.region);
    const auto* problem = result ? nullptr : std::get_if<c23::TranslationUnitProblem>(&result.error().failure);
    const bool conflict = expected == enumerator_name_conflict;
    check(bad.diags.empty() && problem && *problem == expected && result.error().at.item == item &&
          bad.region.site(result.error().at.offset).offset == code.rfind(token) &&
          result.error().previous.has_value() == conflict &&
          (!conflict || bad.region.site(result.error().previous->offset).offset == code.find(token)), code);
  };
  for (const std::string_view declaration : {"int A(void);", "extern int A;", "int A;", "typedef int A;",
                                              "typedef int A[2];", "typedef struct { int x; } A;", "enum { A };"}) {
    reject(std::format("{} enum {{ A = 1 }};", declaration), "A", enumerator_name_conflict);
    reject(std::format("enum {{ A = 1 }}; {}", declaration), "A", enumerator_name_conflict);
  }
  reject("enum { N = 2 }; typedef int A[N];", "N", unsupported_array_typedef_bound);
  reject("enum { A, A };", "A", enumerator_name_conflict);
  reject("enum { A = 2147483647, WIDER };", "WIDER", enumerator_out_of_range);
  reject("enum { A = -1U };", "-", enumerator_out_of_range);
  reject("enum { A } instance;", "instance", unsupported_enum_declarator);
  reject("enum { };", "}", expected_enumerator);
}

// N3096 §§6.5.2.1, 6.7.3 and 6.7.6.3. Adjustment removes the
// outer dimension. Its qualifiers apply to the parameter object alone.
void fixed_matrix_parameters() {
  using B = ast::Builtin;
  using K = ast::ConversionKind;
  using Problem = c23::PrototypeProblem;
  constexpr auto file = "/c23-unit/matrix-parameters.c";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  // N3096 §§6.2.2, 6.7.6.1–3 and 6.7.8. Naming the row or
  // naming the complete pointer produces the same parameter type.
  constexpr std::string_view aliases =
      "typedef int Row[2]; typedef int (*View)[2]; typedef Row *Link; typedef int ((*Ptr))[2]; "
      "typedef Row *View; int f(Row *p); int f(View); int f(int (*p)[2]); "
      "int f(const Link p) { return ++p[0][1]; } "
      "int data[2][2]; static Ptr cursor = data; extern View cursor; "
      "int use(void) { extern int (*cursor)[2]; return f(cursor); }";
  const auto alias_input = pp::preprocess(aliases, file);
  const auto alias_unit = analyze(alias_input.region);
  check(alias_input.diags.empty() && alias_unit && alias_unit->functions.size() == 5 &&
        alias_unit->standalone_aliases.size() == 1 && alias_unit->objects.size() == 2, aliases);
  if (alias_unit && alias_unit->functions.size() == 5 && alias_unit->objects.size() == 2) {
    const auto integer = ast::builtin(in, B::int_);
    const auto row = ast::array_of(in, target, integer, ast::int_value(in, target, target.size_type, 2));
    const auto pointer = ast::pointer_to(in, row);
    const auto signature = ast::function_type(in, integer, std::array{pointer}, {.linkage = ast::LangLinkage::c});
    const auto& functions = alias_unit->functions;
    for (unsigned i = 0; i < 4; ++i) {
      const auto& declaration = functions[i].declaration;
      const auto params = in.seqs.elements(declaration.params);
      check(declaration.entity == functions[0].declaration.entity && declaration.type == signature &&
            params.size() == 1 && in.canonical(params.front().type) ==
                (i == 3 ? ast::with_cv(pointer, ast::Cv::const_) : pointer), aliases);
    }
    const auto& cursor = alias_unit->objects[1];
    check(cursor.linkage == ast::Linkage::internal && in.canonical(cursor.type) == pointer &&
          cursor.initializer && functions[3].definition && functions[4].definition, aliases);
    if (functions[4].definition) {
      const auto& fn = *functions[4].definition;
      const auto call = in.ast.get<ast::Call>(returned_expression(in, fn));
      const auto args = in.ast.children(call.args);
      check(in.seqs.elements(fn.body.locals).empty() && call.function == functions[0].declaration.entity &&
            args.size() == 1, aliases);
      if (args.size() == 1) {
        const auto read = in.ast.get<ast::ImplicitConversion>(args.front().id);
        check(read.conversion == K::lvalue_to_rvalue && in.canonical(read.info.type) == pointer &&
              in.ast.get<ast::DeclRef>(read.operand.id).entity == cursor.entity, aliases);
      }
    }
  }

  // The preceding parameter T hides the char alias in the inner bound.
  const auto verify = [&](std::string_view text) {
    const auto input = pp::preprocess(text, file);
    const auto unit = analyze(input.region);
    check(input.diags.empty() && unit && unit->functions.size() == 4 && unit->functions[2].definition &&
          unit->functions[3].definition, text);
    if (!unit || unit->functions.size() != 4 || !unit->functions[2].definition || !unit->functions[3].definition)
      return;
    const auto integer = ast::builtin(in, B::int_);
    const auto element = ast::with_cv(integer, ast::Cv::const_);
    const auto three = ast::int_value(in, target, target.size_type, 3);
    const auto row = ast::array_of(in, target, element, three);
    const auto pointer = ast::pointer_to(in, row);
    const auto object = ast::with_cv(pointer, ast::Cv::const_);
    const auto signature = ast::function_type(in, integer, std::array{integer, pointer}, {.linkage = ast::LangLinkage::c});
    const auto& functions = unit->functions;
    for (unsigned i = 0; i < 3; ++i) {
      const auto& declaration = functions[i].declaration;
      const auto params = in.seqs.elements(declaration.params);
      check(declaration.entity == functions.front().declaration.entity && declaration.type == signature &&
            params.size() == 2 && in.canonical(params[1].type) == (i == 2 ? object : pointer), text);
    }
    const auto& fn = *functions[2].definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    check(slots.size() == 2 && slots[1].type == object && slots[1].flags == sema::local_flag::parameter, text);
    const auto load = in.ast.get<ast::ImplicitConversion>(returned_expression(in, fn));
    const auto cell = in.ast.get<ast::Unary>(load.operand.id);
    const auto column = in.ast.get<ast::Binary>(cell.operand.id);
    const auto decay = in.ast.get<ast::ImplicitConversion>(column.lhs.id);
    const auto selected = in.ast.get<ast::Unary>(decay.operand.id);
    const auto advance = in.ast.get<ast::Binary>(selected.operand.id);
    const auto param = in.ast.get<ast::ImplicitConversion>(advance.lhs.id);
    check(load.conversion == K::lvalue_to_rvalue && cell.info.type == element &&
          column.info.type == ast::pointer_to(in, element) && decay.conversion == K::array_to_pointer &&
          selected.info.type == row && advance.info.type == pointer && param.conversion == K::lvalue_to_rvalue &&
          param.info.type == pointer && in.ast.get<ast::LocalRef>(param.operand.id).local == 1 &&
          input.region.site(fn.begin + 2 + advance.rhs.at).offset == text.find("1][2]") &&
          input.region.site(fn.begin + 2 + column.rhs.at).offset == text.find("2];"), text);
    const auto call = in.ast.get<ast::Call>(returned_expression(in, *functions[3].definition));
    const auto args = in.ast.children(call.args);
    check(call.function == functions[0].declaration.entity && args.size() == 2, text);
    if (args.size() == 2) {
      const auto qualify = in.ast.get<ast::ImplicitConversion>(args[1].id);
      const auto source = in.ast.get<ast::ImplicitConversion>(qualify.operand.id);
      check(qualify.conversion == K::qualification && qualify.info.type == pointer &&
            source.conversion == K::array_to_pointer &&
            source.info.type == ast::pointer_to(in, ast::array_of(in, target, integer, three)), text);
    }
  };
  verify("typedef char T; typedef int Row[3]; "
         "int read(int, const int [][3]); int read(int n, const Row a[2]); "
         "int read(int T, const int a[const 2][sizeof(T)-1]) { return a[1][2]; } "
         "int use(void) { int m[2][3] = {}; return read(0, m); }");
  verify("typedef char T; int read(int, const int (*)[3]); int read(int n, const int a[][3]); "
         "int read(int T, const int (*const a)[sizeof(T)-1]) { return a[1][2]; } "
         "int use(void) { int m[2][3] = {}; return read(0, m); }");

  constexpr std::string_view writable =
      "typedef int Row[3]; int f(Row a[2]); int f(int a[const 2][3]) { return ++a[1][2]; }";
  const auto update = pp::preprocess(writable, file);
  const auto accepted = analyze(update.region);
  check(update.diags.empty() && accepted && accepted->functions.size() == 2 &&
        accepted->functions[0].declaration.type == accepted->functions[1].declaration.type &&
        accepted->functions[1].definition, "outer bracket const leaves the row elements writable");

  constexpr std::string_view minimum =
      "int use(int [static 2][3]); int use(int a[][3]); "
      "int use(int a[const static 1 + 1][3]) { return ++a[1][2]; }";
  const auto rows = pp::preprocess(minimum, file);
  const auto grouped = analyze(rows.region);
  check(rows.diags.empty() && grouped && grouped->functions.size() == 3 && grouped->functions.back().definition &&
        grouped->functions[0].declaration.entity == grouped->functions[2].declaration.entity &&
        grouped->functions[1].declaration.type == grouped->functions[2].declaration.type, minimum);

  for (const std::string_view source : {"int f(int a[][2]); int f(int a[][3]);",
                                        "int f(int a[][2]); int f(const int a[][2]);",
                                        "typedef int Row[2]; int f(Row *); int f(int (*)[3]);",
                                        "typedef int Row[2]; int f(const Row *); int f(int (*)[2]);",
                                        "int f(int (*)[2]); int f(int a[][3]);",
                                        "int f(int a[][2]); int f(const int (*a)[2]);",
                                        "int f(int (*)[2][3]); int f(int (*a)[3][2]);",
                                        "int f(int a[][2]); int f(int **a);"}) {
    const auto tokens = pp::preprocess(source, file);
    const auto result = analyze(tokens.region);
    const auto* conflict = result ? nullptr : std::get_if<c23::FunctionDeclarationError>(&result.error().failure);
    check(tokens.diags.empty() && conflict && conflict->problem == c23::FunctionDeclarationProblem::incompatible_type &&
          result.error().previous && tokens.region.site(result.error().previous->offset).offset == source.find("f(") &&
          tokens.region.site(result.error().at.offset).offset == source.rfind("f("), source);
  }
  const auto reject = [&](std::string_view source, std::size_t offset, Problem expected) {
    const auto tokens = pp::preprocess(source, file);
    const auto result = analyze(tokens.region);
    const auto* error = result ? nullptr : std::get_if<c23::PrototypeError>(&result.error().failure);
    check(tokens.diags.empty() && error && error->problem == expected &&
          tokens.region.site(error->token).offset == offset && result.error().at.offset == error->token, source);
  };
  for (const std::string_view bound : {"0", "-1", "2 - 2"}) {
    const auto inner = std::format("int f(int a[][{}]);", bound);
    reject(inner, inner.find(bound), Problem::invalid_array_bound);
    const auto fixed = std::format("int f(int (*a)[{}]);", bound);
    reject(fixed, fixed.find(bound), Problem::invalid_array_bound);
    for (const auto ending : {";", " { return 0; }"}) {
      const auto source = std::format("int f(int a[static const {}]){}", bound, ending);
      reject(source, source.find(bound), Problem::invalid_array_bound);
    }
  }
  for (const auto& [source, marker, problem] : std::array{
           std::tuple{"int f(int (*a)[]);", "]", Problem::unsupported_array_bound},
           std::tuple{"int f(int (*)[*]);", "*", Problem::unsupported_array_bound},
           std::tuple{"int f(int (*a)[static 3]);", "static", Problem::unsupported_parameter_declarator},
           std::tuple{"int f(int (*a)[const 3]);", "const", Problem::unsupported_parameter_declarator},
           std::tuple{"int f(int (*a)[2][volatile 3]);", "volatile", Problem::unsupported_parameter_declarator},
           std::tuple{"int f(int a[static]);", "]", Problem::expected_static_array_bound},
           std::tuple{"int f(int a[static *]);", "*", Problem::expected_static_array_bound},
           std::tuple{"int f(int a[static const]);", "]", Problem::expected_static_array_bound},
           std::tuple{"int f(int a[static static 3]);", "static", Problem::unsupported_parameter_declarator},
           std::tuple{"int f(int a[][static 3]);", "static", Problem::unsupported_parameter_declarator},
           std::tuple{"int f(int a[static 2][static 3]);", "static", Problem::unsupported_parameter_declarator}})
    reject(source, std::string_view(source).rfind(marker), problem);
  constexpr std::string_view grouped_variable = "int f(int n, int (*a)[n]) { return 0; }";
  reject(grouped_variable, grouped_variable.find("n]"), Problem::unsupported_array_bound);
  std::string explicit_rows = "int f(int (*a)";
  for (unsigned i = 0; i < 32; ++i) explicit_rows += "[1]";
  const auto full = pp::preprocess(explicit_rows + ");", file);
  check(full.diags.empty() && analyze(full.region), "an explicit pointer has no adjusted outer dimension");
  reject(explicit_rows + "[1]);", explicit_rows.size(), Problem::unsupported_parameter_declarator);
  constexpr std::string_view variable = "int f(int n, int a[][n]) { return 0; }";
  reject(variable, variable.find("n]"), Problem::unsupported_array_bound);
  for (const bool alias : {false, true}) {
    std::string prefix = alias ? "typedef int Row[1]; int f(Row a[]" : "int f(int a[]";
    for (unsigned i = 1 + unsigned(alias); i < 32; ++i) prefix += "[1]";
    const auto limit = pp::preprocess(prefix + ");", file);
    check(limit.diags.empty() && analyze(limit.region), "the rank limit counts the adjusted dimension and aliases");
    reject(prefix + "[1]);", prefix.size(), Problem::unsupported_parameter_declarator);
  }
}

// N3096 §§6.7.6.2, 6.7.6.3. Check the written element size before
// adjustment. The largest permitted array needs no storage in the callee.
void fixed_parameter_array_limits() {
  using Problem = c23::TranslationUnitProblem;
  constexpr auto file = "/c23-unit/parameter-array-limits.c";
  HeaderHost host;
  for (const auto* target : {&ast::x86_64_linux, &ast::wasm32_unknown}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pp::Session session(host, config);
      const auto bits = target == &ast::wasm32_unknown ? 31 : mode == ast::Compatibility::clang ? 61 : 63;
      const auto ceiling = (ast::u64{1} << bits) - 1;
      // Each row fits individually. The written outer count still
      // has to fit the target before it disappears from the signature.
      for (const auto rows : {ceiling / 12, ceiling / 12 + 1}) {
        const auto text = std::format("int f(int a[{}ULL][3]);", rows);
        const auto input = pp::preprocess(session, text, file);
        ast::Interners in;
        std::pmr::monotonic_buffer_resource arena;
        const auto tu = c23::analyze_translation_unit(in, *target, mode, ast::seed(file), ast::ItemId{1},
                                                      input.region, &arena);
        if (rows == ceiling / 12) {
          check(input.diags.empty() && tu && tu->functions.size() == 1, text);
        } else {
          const auto* problem = tu ? nullptr : std::get_if<Problem>(&tu.error().failure);
          check(input.diags.empty() && problem && *problem == Problem::object_array_bound_too_large &&
                input.region.site(tu.error().at.offset).offset == text.find('[') + 1, text);
        }
      }
      for (const bool pointer : {false, true}) {
        const auto last = ceiling / (pointer ? target->pointer_size : 4);
        for (const std::string_view ending : {";", " { return 0; }"}) {
          // Multiplying 2^62 by either element size wraps to zero in 64 bits.
          for (const auto& [bound, fits] : std::array{
                   std::pair{std::format("{}ULL", last), true},
                   std::pair{std::format("{}ULL", last + 1), false},
                   std::pair{std::format("{}ULL", ast::u64{1} << 62), false},
                   std::pair{std::format("const 1ULL + {}ULL", last - 1), true},
                   std::pair{std::format("const 1ULL + {}ULL", last), false}}) {
            const auto text = std::format("int f(int {}a[{}]){}", pointer ? "*" : "", bound, ending);
            const auto input = pp::preprocess(session, text, file);
            ast::Interners in;
            std::pmr::monotonic_buffer_resource arena;
            const auto tu = c23::analyze_translation_unit(in, *target, mode, ast::seed(file), ast::ItemId{1},
                                                          input.region, &arena);
            if (fits) {
              check(input.diags.empty() && tu && tu->functions.size() == 1, text);
            } else {
              const auto* problem = tu ? nullptr : std::get_if<Problem>(&tu.error().failure);
              check(input.diags.empty() && problem && *problem == Problem::object_array_bound_too_large &&
                    !tu.error().previous && input.region.site(tu.error().at.offset).offset ==
                        text.find_first_of("0123456789", text.find('[')), text);
            }
          }
        }
      }
    }
  }
}

// N3096 §§6.2.7, 6.4.5 and 6.7.10/15. Compare each typed array element
// after decoding and applying the visible composite bound.
void file_scope_string_arrays() {
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  std::pmr::monotonic_buffer_resource arena;
  constexpr auto file = "/c23-unit/string-arrays.c";
  constexpr ast::ItemId item{1};
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item, region, &arena);
  };
  using B = ast::Builtin;
  struct Case {
    std::string_view source, bytes;
    std::optional<B> writable = {};
    ast::Linkage linkage = ast::Linkage::external;
  };
  using namespace std::string_view_literals;
  for (const auto& [source, bytes, writable, linkage] : std::array{
           Case{"#define VERSION \"C23\"\nextern const char route[];\n"
                "const char route[] = VERSION \" native\"; extern const char route[];", "C23 native\0"sv},
           Case{R"(const char route[1 + sizeof(int)] = "abc";)", "abc\0\0"sv},
           Case{R"(const char route[] = "";)", "\0"sv},
           Case{R"(const char route[] = "A\0" "\n\377";)", "A\0\n\377\0"sv},
           Case{R"(extern const char route[]; const char route[3] = "abc"; extern const char route[];)", "abc"sv},
           Case{R"(extern const char route[3]; const char route[] = "a\0b";)", "a\0b"sv},
           Case{R"(extern const char route[5]; const char route[] = "abc"; extern const char route[];)", "abc\0\0"sv},
           Case{R"(typedef unsigned char Path[4]; static Path route = "ab";)", "ab\0\0"sv,
                B::unsigned_char, ast::Linkage::internal},
           Case{R"(char route[] = "ab";)", "ab\0"sv, B::char_},
           Case{R"(static char route[] = {""}; extern char route[1];)", "\0"sv, B::char_, ast::Linkage::internal},
           Case{R"(signed char route[] = {"\200\0" "\377",};)", "\200\0\377\0"sv, B::signed_char},
           Case{R"(static signed char route[3] = "\200\0\377";)", "\200\0\377"sv,
                B::signed_char, ast::Linkage::internal},
           Case{R"(extern unsigned char route[5]; unsigned char route[] = {"\377" "\0b"};)",
                "\377\0b\0\0"sv, B::unsigned_char},
           Case{R"(static unsigned char route[] = "a\377";)", "a\377\0"sv, B::unsigned_char, ast::Linkage::internal},
           Case{"unsigned char route[4] = {-1, 0, 258};", "\377\0\2\0"sv, B::unsigned_char}}) {
    const auto character = ast::builtin(in, writable.value_or(B::char_));
    const auto element = writable ? character : ast::with_cv(character, ast::Cv::const_);
    const auto input = pp::preprocess(session, source, file);
    const auto parsed = analyze(input.region);
    check(input.diags.empty() && parsed && parsed->objects.size() == 1 && parsed->functions.empty(), source);
    if (!parsed || parsed->objects.size() != 1) continue;
    const auto& object = parsed->objects.front();
    const auto bound = ast::int_value(in, target, ast::builtin(in, target.size_type), ast::Bits128{bytes.size(), 0});
    const auto type = ast::array_of(in, target, element, bound);
    check(object.type == type && object.linkage == linkage && !object.first_tentative &&
          object.initializer && input.region.site(object.first_token).offset == source.find("route") &&
          input.region.site(object.initializer->definition_token).offset == source.rfind("route", source.find('=')),
          source);
    if (!object.initializer) continue;
    const auto init = object.initializer->value;
    const bool aggregate = init != ast::ConstId::none && in.values.is<ast::VAggregate>(init);
    check(aggregate, source);
    if (!aggregate) continue;
    const auto value = in.values.get<ast::VAggregate>(init);
    const auto contents = in.seqs.elements(value.elems);
    check(value.type == type && contents.size() == bytes.size(), source);
    if (contents.size() != bytes.size()) continue;
    for (std::size_t i = 0; i < bytes.size(); ++i)
      check(contents[i] == ast::int_value(in, target, character, static_cast<unsigned char>(bytes[i])), source);
  }

  using enum c23::TranslationUnitProblem;
  const auto reject = [&](std::string_view source, std::string_view token, c23::TranslationUnitProblem reason,
                          std::optional<std::size_t> previous = {}) {
    const auto input = pp::preprocess(session, source, file);
    const auto invalid = analyze(input.region);
    const auto* problem = invalid ? nullptr : std::get_if<c23::TranslationUnitProblem>(&invalid.error().failure);
    check(input.diags.empty() && problem && *problem == reason && invalid.error().at.item == item &&
          input.region.site(invalid.error().at.offset).offset == source.rfind(token) &&
          invalid.error().previous.has_value() == previous.has_value() &&
          (!previous || input.region.site(invalid.error().previous->offset).offset == *previous), source);
  };
  // A tentative external array completes to one element. A complete array
  // with an empty initializer uses no dense payload, even over the image limit.
  constexpr std::string_view compact =
      "char rows[]; static signed char zeros[268435457]; extern signed char zeros[] = {};";
  const auto input = pp::preprocess(session, compact, file);
  const auto parsed = analyze(input.region);
  const auto one = ast::int_value(in, target, target.size_type, 1);
  check(input.diags.empty() && parsed && parsed->objects.size() == 2 &&
        parsed->objects[0].type == ast::array_of(in, target, ast::builtin(in, B::char_), one) &&
        parsed->objects[0].first_tentative && !parsed->objects[0].initializer &&
        parsed->objects[1].linkage == ast::Linkage::internal && parsed->objects[1].initializer &&
        parsed->objects[1].initializer->value == ast::ConstId::none, compact);

  // Reserve room for two bytes and both copies of their constant IDs.
  const auto available = (ast::u64{1} << 28) - 2 * (target[B::unsigned_char].size + 2 * sizeof(ast::ConstId));
  for (const auto definition : {R"(static unsigned char route[] = {"a",};)",
                                R"(static const char route[] = "a";)",
                                R"(static const char route[2]; extern const char route[] = "a";)"}) {
    const auto dense = [&](ast::u64 count) {
      return std::format("static const unsigned char space[{}]; {}", count, definition);
    };
    const auto exact = pp::preprocess(session, dense(available), file);
    const auto fits = analyze(exact.region);
    check(exact.diags.empty() && fits && fits->objects.size() == 2, definition);
    reject(dense(available + 1), "\"a\"", dense_array_initializer_too_large);
  }
  reject(R"(static const char route[1] = "ab";)", "\"ab\"", string_array_too_short);
  reject(R"(char route[4294967296UL] = "a";)", "\"a\"", dense_array_initializer_too_large);
  reject(R"(unsigned char route[1] = {"a\0"};)", "\"a", string_array_too_short);
  reject(R"(static signed char route[1] = "a" "b";)", "\"a\"", string_array_too_short);
  reject(R"(char route[] = u8"ab";)", "u8", unsupported_string_array_initializer);
  reject(R"(static unsigned char route[] = {L"ab"};)", "L", unsupported_string_array_initializer);
  reject(R"(char route[] = {"a", 1};)", "1", unsupported_string_array_initializer);
  reject("signed char route[1] = {1, 2};", "2", excess_array_initializer_elements);
  reject("unsigned char route[] = {};", "{", empty_initializer_for_incomplete_array);
  reject("static char route[];", "[", incomplete_internal_tentative_array);
  constexpr std::string_view mixed = R"(static char route[] = "a"; extern signed char route[2];)";
  reject(mixed, "route", incompatible_object_type, mixed.find("route"));

  reject("const char route[] = 3;", "3", unsupported_static_const_array_initializer);
  reject(R"(const char route[] = u8"south";)", "u8", unsupported_string_array_initializer);
  reject(R"(const char route[2] = "abc";)", "\"abc\"", string_array_too_short);
  reject(R"(extern const char route[1]; const char route[] = "a\0";)", "\"a", string_array_too_short);
  reject(R"(const char route[0] = "";)", "0", invalid_object_array_bound);
  reject(R"(const char route[18446744073709551615ULL] = "a";)", "18446744073709551615ULL", object_array_bound_too_large);
  reject(R"(const char route[4294967296UL] = "a";)", "\"a\"", dense_array_initializer_too_large);
  constexpr std::string_view conflict =
      R"(extern const char route[]; extern const char route[3]; const char route[4] = "abc";)";
  reject(conflict, "route", incompatible_object_type, conflict.find("route[3]"));
  constexpr std::string_view inferred =
      R"(extern const char route[]; const char route[] = "abc"; extern const char route[3];)";
  reject(inferred, "route", incompatible_object_type, inferred.find("route[] ="));
  constexpr std::string_view duplicate =
      R"(extern const char route[]; const char route[3] = "abc"; const char route[] = "xyz";)";
  reject(duplicate, "route", duplicate_initialized_object, duplicate.find("route[3]"));
}

// Replay a single literal token so the scanner sees a wide bound without
// preprocessing a large file. At the limit, parsing stops at the second
// adjacent literal. One token over, the draft budget rejects the first.
void file_array_bound_token_budget() {
  using Problem = c23::TranslationUnitProblem;
  constexpr auto file = "/c23-unit/file-array-budget.c";
  constexpr ast::ItemId item{1};
  constexpr ast::u32 start = 4;
  constexpr ast::u32 limit = ast::max_node_index / 8;
  auto input = pp::preprocess("extern int a[1];", file);
  auto& tokens = input.region.tokens;
  const auto literal = tokens[start];
  tokens.insert(tokens.begin() + start + 1, limit, literal);
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto verify = [&](ast::u32 at) {
    for (const bool alias : {false, true}) {
      tokens.front().kind = alias ? lex::Tk::kw_typedef : lex::Tk::kw_extern;
      const auto result = c23::analyze_translation_unit(in, ast::x86_64_linux, ast::Compatibility::spec,
                                                         ast::seed(file), item, input.region, &arena);
      const auto* problem = result ? nullptr : std::get_if<Problem>(&result.error().failure);
      const auto expected = alias ? Problem::unsupported_array_typedef_bound : Problem::unsupported_object_array_bound;
      check(problem && *problem == expected && result.error().at == ast::Loc{item, at} && !result.error().previous,
            alias ? "array typedef bound token budget" : "file object bound token budget");
    }
  };
  verify(start);
  tokens.erase(tokens.begin() + start + limit);
  verify(start + 1);
}

void file_scope_tentative_int_arrays() {
  using Problem = c23::TranslationUnitProblem;
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  HeaderHost host;
  constexpr auto file = "/c23-unit/tentative-array.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view source = "extern int rows[];\nint rows[];\nextern int rows[];\n"
                                      "int rows[];\nextern int unused[];\n";
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto incomplete = ast::array_of(in, target, int_type);
  const auto one = ast::int_value(in, target, ast::builtin(in, target.size_type), 1);
  const auto complete = ast::array_of(in, target, int_type, one);
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, ast::seed(file), item, region, &arena);
    };
    const auto input = pp::preprocess(session, source, file);
    std::vector<ast::QualType> bound_types;
    const auto bind = [&](ast::NameId name, ast::QualType type, ast::Linkage linkage) {
      check(linkage == ast::Linkage::external, "both omitted-bound names have external linkage");
      bound_types.push_back(type);
      return in.entities.add<ast::EntityId>(ast::mix(ast::seed(file), in.names.fp(name)));
    };
    const auto accepted = c23::analyze_translation_unit(in, target, mode, ast::seed(file), item, input.region,
                                                        &arena, {}, false, c23::BindFileIntObject(bind));
    const bool two_objects = input.diags.empty() && accepted && accepted->objects.size() == 2;
    check(two_objects && bound_types == std::vector{incomplete, incomplete},
          "bind both direct int array names with their incomplete type");
    if (two_objects) {
      const auto& rows = accepted->objects[0];
      const auto& unused = accepted->objects[1];
      check(rows.type == complete && rows.linkage == ast::Linkage::external && rows.first_tentative && !rows.initializer &&
            input.region.site(rows.first_token).offset == source.find("rows") &&
            input.region.site(*rows.first_tentative).offset == source.find("rows", source.find('\n')),
            "only the tentative definition acquires the one-element target bound and retains both name sites");
      check(unused.type == incomplete && unused.entity != rows.entity && !unused.first_tentative && !unused.initializer,
            "the extern-only array stays incomplete");
    }
    const auto standalone = pp::preprocess(session, "int bare[];", file);
    const auto bare = analyze(standalone.region);
    check(bare && bare->objects.size() == 1 && bare->objects[0].type == complete &&
          !bare->objects[0].first_bound && bare->objects[0].first_tentative == bare->objects[0].first_token,
          "complete a bare tentative definition without any preceding extern");
    const auto three = ast::int_value(in, target, ast::builtin(in, target.size_type), 3);
    const auto fixed = ast::array_of(in, target, int_type, three);
    // N3096 §§6.2.7, 6.7.8 and 6.9.2. The use of the alias supplies
    // the bound at each object name, independently of the typedef site.
    constexpr std::string_view aliases =
        "typedef int Row[3]; extern int rows[]; Row rows = {1, 2}, object; "
        "static Row hidden; extern int hidden[] = {}; extern int rows[3];";
    const auto alias_input = pp::preprocess(session, aliases, file);
    const auto via_alias = analyze(alias_input.region);
    check(alias_input.diags.empty() && via_alias && via_alias->standalone_aliases.size() == 1 &&
          via_alias->objects.size() == 3, aliases);
    if (via_alias && via_alias->standalone_aliases.size() == 1 && via_alias->objects.size() == 3) {
      const auto& rows = via_alias->objects[0];
      const auto& object = via_alias->objects[1];
      const auto& hidden = via_alias->objects[2];
      check(in.canonical(via_alias->standalone_aliases.front().type) == fixed && rows.entity != object.entity &&
            rows.entity != hidden.entity && object.entity != hidden.entity, aliases);
      check(in.canonical(rows.type) == fixed && rows.linkage == ast::Linkage::external && !rows.first_tentative &&
            alias_input.region.site(rows.first_token).offset == aliases.find("rows[]") &&
            rows.initializer && rows.first_bound == rows.initializer->definition_token &&
            alias_input.region.site(*rows.first_bound).offset == aliases.find("rows ="), aliases);
      check(in.canonical(object.type) == fixed && object.linkage == ast::Linkage::external && !object.initializer &&
            object.first_bound == object.first_token && object.first_tentative == object.first_token &&
            alias_input.region.site(object.first_token).offset == aliases.find("object"), aliases);
      check(in.canonical(hidden.type) == fixed && hidden.linkage == ast::Linkage::internal &&
            hidden.first_bound == hidden.first_token && hidden.first_tentative == hidden.first_token &&
            alias_input.region.site(hidden.first_token).offset == aliases.find("hidden;") &&
            hidden.initializer && hidden.initializer->value == ast::ConstId::none &&
            alias_input.region.site(hidden.initializer->definition_token).offset == aliases.find("hidden[]"), aliases);
      const auto init = rows.initializer ? rows.initializer->value : ast::ConstId::none;
      const bool aggregate = init != ast::ConstId::none && in.values.is<ast::VAggregate>(init);
      check(aggregate, aliases);
      if (aggregate) {
        const auto value = in.values.get<ast::VAggregate>(init);
        const auto elems = in.seqs.elements(value.elems);
        check(in.canonical(value.type) == fixed && elems.size() == 3 &&
              elems[0] == ast::int_value(in, target, int_type, 1) &&
              elems[1] == ast::int_value(in, target, int_type, 2) &&
              elems[2] == ast::int_value(in, target, int_type, 0), aliases);
      }
    }
    // N3096 §§6.2.1, 6.2.7 and 6.7.6.2. The next declarator sees
    // the just-completed type. A later typedef uses the same bound path.
    constexpr std::string_view computed =
        "typedef unsigned short Width; extern int first[]; "
        "int first[1 + sizeof(Width)], next[sizeof first / sizeof first[0]] = {4, 6}; "
        "typedef int Copy[sizeof(next) / sizeof(int)]; extern int first[3ULL];";
    const auto scoped = pp::preprocess(session, computed, file);
    const auto shapes = analyze(scoped.region);
    check(scoped.diags.empty() && shapes && shapes->objects.size() == 2 && shapes->standalone_aliases.size() == 1, computed);
    if (shapes && shapes->objects.size() == 2 && shapes->standalone_aliases.size() == 1) {
      const auto& first = shapes->objects[0];
      const auto& next = shapes->objects[1];
      check(first.type == fixed && next.type == fixed && in.canonical(shapes->standalone_aliases[0].type) == fixed &&
            first.first_bound && first.first_tentative == first.first_bound &&
            scoped.region.site(first.first_token).offset == computed.find("first[]") &&
            scoped.region.site(*first.first_bound).offset == computed.find("first[1") &&
            next.first_bound == next.first_token && next.initializer &&
            scoped.region.site(next.initializer->definition_token).offset == computed.find("next["),
            "retain the first explicit extent and normalize object and alias bounds to the same size_t");
      if (next.initializer && next.initializer->value != ast::ConstId::none &&
          in.values.is<ast::VAggregate>(next.initializer->value)) {
        const auto value = in.values.get<ast::VAggregate>(next.initializer->value);
        const auto elements = in.seqs.elements(value.elems);
        check(value.type == fixed && elements.size() == 3 && elements[0] == ast::int_value(in, target, int_type, 4) &&
              elements[1] == ast::int_value(in, target, int_type, 6) &&
              elements[2] == ast::int_value(in, target, int_type, 0),
              "the computed array bound includes a zero-filled tail");
      } else {
        check(false, "retain the initialized array payload");
      }
    }
    // N3096 §§6.2.2, 6.2.7, 6.7.6.1–2 and 6.9.2. Redeclarations
    // preserve the first bound site and qualifications at each pointer level.
    constexpr std::string_view pointers =
        "#define COUNT 2U\n"
        "typedef const char Code; typedef int *P;\n"
        "extern Code *labels[COUNT]; extern const char *labels[02]; extern Code *labels[1+1];\n"
        "extern const void *payloads[3]; extern volatile int *const volatile entries[3];\n"
        "extern int volatile *volatile const entries[03]; extern P *slots[2]; extern int **slots[2];\n"
        "extern int count, *const fixed[3]; extern const P fixed[3];";
    const auto pointer_input = pp::preprocess(session, pointers, file);
    const auto pointer_unit = analyze(pointer_input.region);
    check(pointer_input.diags.empty() && pointer_unit && pointer_unit->objects.size() == 6 &&
          pointer_unit->functions.empty(), pointers);
    if (pointer_unit && pointer_unit->objects.size() == 6) {
      const auto two = ast::int_value(in, target, target.size_type, 2);
      const auto pointer = ast::pointer_to(in, int_type);
      const auto code = ast::builtin(in, ast::Builtin::char_, ast::Cv::const_);
      const auto opaque = ast::builtin(in, ast::Builtin::void_, ast::Cv::const_);
      const auto entry = ast::pointer_to(in, ast::with_cv(int_type, ast::Cv::volatile_));
      const std::array types{
          ast::array_of(in, target, ast::pointer_to(in, code), two),
          ast::array_of(in, target, ast::pointer_to(in, opaque), three),
          ast::array_of(in, target, ast::with_cv(entry, ast::Cv::const_volatile), three),
          ast::array_of(in, target, ast::pointer_to(in, pointer), two), int_type,
          ast::array_of(in, target, ast::with_cv(pointer, ast::Cv::const_), three)};
      constexpr std::array names{"labels", "payloads", "entries", "slots", "count", "fixed"};
      std::set<ast::EntityId> entities;
      for (unsigned i = 0; i < types.size(); ++i) {
        const auto& object = pointer_unit->objects[i];
        check(in.canonical(object.type) == types[i] && object.linkage == ast::Linkage::external &&
              !object.first_tentative && !object.initializer && object.entity != ast::EntityId::none &&
              entities.insert(object.entity).second && in.names.spelling(object.name) == names[i] &&
              pointer_input.region.site(object.first_token).offset == pointers.find(names[i]) &&
              (i == 4 ? !object.first_bound : object.first_bound == object.first_token), pointers);
      }
    }
    const auto stars = std::string(127, '*');
    const auto deepest = pp::preprocess(session, "extern int " + stars + "slots[1];", file);
    check(deepest.diags.empty() && analyze(deepest.region), "the last pointer level is available for decay");
    const auto beyond = "typedef int *P; extern P " + stars + "slots[1];";
    const auto too_deep = pp::preprocess(session, beyond, file);
    const auto overflowed = analyze(too_deep.region);
    const auto* depth = overflowed ? nullptr : std::get_if<Problem>(&overflowed.error().failure);
    check(too_deep.diags.empty() && depth && *depth == Problem::unsupported_declarator &&
          too_deep.region.site(overflowed.error().at.offset).offset == beyond.find('['), beyond);

    // N3096 §§6.2.2, 6.7 and 6.9.2. Each declarator starts from the
    // common specifiers and inherits linkage and prior bounds by name.
    constexpr std::string_view mixed =
        "static int hidden; extern int visible, hidden = 7, data[3]; "
        "int value = 2, other = 3, data[] = {}, width = sizeof((1, 2)), tail;";
    const auto list = pp::preprocess(session, mixed, file);
    const auto declarations = analyze(list.region);
    check(list.diags.empty() && declarations && declarations->objects.size() == 7, mixed);
    if (declarations && declarations->objects.size() == 7) {
      const auto& group = declarations->objects;
      const auto& hidden = group[0];
      const auto& visible = group[1];
      const auto& data = group[2];
      check(hidden.linkage == ast::Linkage::internal && hidden.first_tentative == hidden.first_token &&
            hidden.initializer && hidden.initializer->value == ast::int_value(in, target, int_type, 7) &&
            list.region.site(hidden.initializer->definition_token).offset == mixed.find("hidden =") &&
            visible.linkage == ast::Linkage::external && !visible.first_tentative && !visible.initializer,
            "only the visible prior static declaration gives its extern declarator internal linkage");
      check(data.type == fixed && data.linkage == ast::Linkage::external && data.first_bound == data.first_token &&
            !data.first_tentative && data.initializer && data.initializer->value == ast::ConstId::none &&
            list.region.site(data.first_token).offset == mixed.find("data[3]") &&
            list.region.site(data.initializer->definition_token).offset == mixed.find("data[]"),
            "the incomplete definition takes its bound from the earlier list");
      for (const auto& [index, name, value] : std::array{
               std::tuple{3u, "value", 2}, std::tuple{4u, "other", 3}, std::tuple{5u, "width", 4}}) {
        const auto& entry = group[index];
        check(entry.type == int_type && entry.initializer && entry.initializer->definition_token == entry.first_token &&
              entry.initializer->value == ast::int_value(in, target, int_type, value) &&
              list.region.site(entry.first_token).offset == mixed.find(name), name);
      }
      check(group[6].type == int_type && group[6].first_tentative == group[6].first_token &&
            !group[6].initializer && list.region.site(group[6].first_token).offset == mixed.find("tail"),
            "the final tentative scalar follows the nested comma and its initializer");
    }
    for (const std::string_view text : {
             "int rows[], other[];",
             "static const unsigned char rows[3], other[3];",
             "static const unsigned short rows[3] = {1, 2}, other[3] = {3, 4};",
             R"(const char rows[] = "abc", other[2] = "xy";)"}) {
      const auto arrays = pp::preprocess(session, text, file);
      const auto result = analyze(arrays.region);
      check(arrays.diags.empty() && result && result->objects.size() == 2 &&
            result->objects[0].entity != result->objects[1].entity &&
            (!text.starts_with("int ") || (result->objects[0].type == complete && result->objects[1].type == complete)) &&
            arrays.region.site(result->objects[1].first_token).offset == text.find("other"), text);
    }

    enum class Tentative { none, first, last };
    struct FixedCase { std::string_view text; Tentative tentative; };
    for (const auto& [text, tentative] : std::array{
             FixedCase{"int rows[3];", Tentative::first},
             FixedCase{"int rows[1+2];", Tentative::first},
             FixedCase{"int rows[]; extern int rows[1 ? 3U : 1 / 0]; int rows[3];", Tentative::first},
             FixedCase{"int rows[3U]; int rows[0x3ULL];", Tentative::first},
             FixedCase{"int rows[]; extern int rows[3];", Tentative::first},
             FixedCase{"extern int rows[3]; int rows[];", Tentative::last},
             FixedCase{"int rows[3]; int rows[];", Tentative::first},
             FixedCase{"int rows[]; int rows[3];", Tentative::first},
             FixedCase{"extern int rows[]; extern int rows[3];", Tentative::none},
             FixedCase{"extern int rows[3];", Tentative::none},
             FixedCase{"extern int rows[]; extern int rows[3]; int rows[];", Tentative::last},
             FixedCase{"int rows[]; extern int rows[3]; int rows[];", Tentative::first},
         }) {
      const auto first_site = text.find("rows");
      const auto tentative_site = tentative == Tentative::first ? first_site :
          tentative == Tentative::last ? text.rfind("rows") : std::string_view::npos;
      bound_types.clear();
      const auto unit = pp::preprocess(session, text, file);
      const auto analyzed = c23::analyze_translation_unit(in, target, mode, ast::seed(file), item, unit.region,
                                                          &arena, {}, false, c23::BindFileIntObject(bind));
      const bool expected = analyzed && analyzed->objects.size() == 1;
      check(unit.diags.empty() && expected && bound_types == std::vector{
                text.substr(first_site).starts_with("rows[]") ? incomplete : fixed}, text);
      if (!expected) continue;
      const auto& object = analyzed->objects.front();
      const auto definition = object.first_tentative.transform([&](ast::u32 token) {
        return std::size_t{unit.region.site(token).offset};
      });
      const auto bound_site = text.substr(first_site).starts_with("rows[]") ? text.find("rows", first_site + 1) : first_site;
      check(object.type == fixed && !object.initializer && unit.region.site(object.first_token).offset == first_site &&
            object.first_bound && unit.region.site(*object.first_bound).offset == bound_site &&
            definition.value_or(std::string_view::npos) == tentative_site, text);
    }
    // N3096 §§6.2.2, 6.2.7, 6.9.2. A prior complete internal declaration
    // supplies the bound for both tentative and initialized redeclarations.
    for (const std::string_view text : {"static int rows[3];",
                                        "static int rows[3]; static int rows[]; extern int rows[3];",
                                        "static int rows[3]; extern int rows[] = {};"}) {
      const auto unit = pp::preprocess(session, text, file);
      const auto analyzed = analyze(unit.region);
      check(unit.diags.empty() && analyzed && analyzed->objects.size() == 1, text);
      if (!analyzed || analyzed->objects.size() != 1) continue;
      const auto& object = analyzed->objects.front();
      check(object.linkage == ast::Linkage::internal && object.type == fixed &&
            object.first_bound == object.first_token && object.first_tentative == object.first_token &&
            static_cast<bool>(object.initializer) == text.contains('='), text);
      if (object.initializer)
        check(object.initializer->value == ast::ConstId::none &&
              unit.region.site(object.initializer->definition_token).offset == text.rfind("rows"), text);
    }
    constexpr std::string_view single = "int rows[] = {1};";
    const auto one_item = pp::preprocess(session, single, file);
    const auto initialized = analyze(one_item.region);
    check(one_item.diags.empty() && initialized && initialized->objects.size() == 1 &&
          initialized->objects.front().type == complete && initialized->objects.front().initializer &&
          initialized->objects.front().first_bound == initialized->objects.front().first_token, single);

    // N3096 §§6.7.10 and 6.9.2. An explicit empty definition
    // records its own site even though no constant payload is needed.
    for (const std::string_view text : {"int rows[3] = {};",
                                        "extern int rows[3] = {}; extern int rows[];",
                                        "extern int rows[3]; int rows[] = {}; extern int rows[];"}) {
      const auto unit = pp::preprocess(session, text, file);
      const auto analyzed = analyze(unit.region);
      check(unit.diags.empty() && analyzed && analyzed->objects.size() == 1, text);
      if (!analyzed || analyzed->objects.size() != 1) continue;
      const auto& object = analyzed->objects.front();
      check(object.type == fixed && object.first_bound == object.first_token && !object.first_tentative &&
            object.initializer && object.initializer->value == ast::ConstId::none &&
            unit.region.site(object.initializer->definition_token).offset == text.rfind("rows", text.find('=')), text);
    }
    for (const auto& [text, expected] : std::array{
             std::pair{std::string_view{"typedef int Row[3]; int rows[3]; extern const Row rows;"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"typedef int Row[3]; Row rows; extern const int rows[3];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"typedef int Row[3]; extern Row rows; int rows[2];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"typedef int Row[3]; extern int rows[2]; Row rows;"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"typedef int Row[3]; Row rows = {1}; int rows[3] = {};"},
                       Problem::duplicate_initialized_object},
             std::pair{std::string_view{"extern int rows[]; int rows[] = {1, 2}; extern int rows[3];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"extern int rows[]; int rows[3] = {}; int rows[] = {};"},
                       Problem::duplicate_initialized_object},
             std::pair{std::string_view{"extern int rows[]; extern int rows[3]; int rows[4] = {};"},
                       Problem::incompatible_object_type}}) {
      const auto unit = pp::preprocess(session, text, file);
      const auto rejected = analyze(unit.region);
      const auto* reason = rejected ? nullptr : std::get_if<Problem>(&rejected.error().failure);
      check(reason && *reason == expected && rejected.error().previous &&
            unit.region.site(rejected.error().at.offset).offset == text.rfind("rows") &&
            unit.region.site(rejected.error().previous->offset).offset == text.find("rows", text.find(';')), text);
    }

    // N3096 §§6.2.2, 6.2.5, 6.9.2. The storage class determines
    // linkage. The qualification belongs to the element, even through aliases.
    const auto word = ast::with_cv(ast::builtin(in, ast::Builtin::unsigned_short), ast::Cv::const_);
    const auto table = ast::array_of(in, target, word, three);
    for (const std::string_view text : {
             "typedef unsigned short Row[3]; static const Row rows; static const unsigned short rows[3];",
             "static const unsigned short rows[3];",
             "static const unsigned short rows[1+2];",
             "typedef unsigned short int Word; typedef Word Slot; static const Slot rows[0x3U]; "
             "static const unsigned short rows[03];",
             "typedef const unsigned short Word; static Word rows[3ULL]; static const Word rows[3];"}) {
      const auto unit = pp::preprocess(session, text, file);
      unsigned bindings = 0;
      const auto local = [&](ast::NameId name, ast::QualType type, ast::Linkage linkage) {
        ++bindings;
        check(linkage == ast::Linkage::internal && type == table, text);
        return in.entities.add<ast::EntityId>(ast::mix(ast::seed(file), in.names.fp(name)));
      };
      const auto analyzed = c23::analyze_translation_unit(in, target, mode, ast::seed(file), item, unit.region,
                                                          &arena, {}, false, c23::BindFileIntObject(local));
      check(unit.diags.empty() && bindings == 1 && analyzed && analyzed->objects.size() == 1, text);
      if (!analyzed || analyzed->objects.size() != 1) continue;
      const auto& object = analyzed->objects.front();
      check(object.linkage == ast::Linkage::internal && in.same_type(object.type, table) && !object.initializer &&
            object.first_bound == object.first_token && object.first_tentative == object.first_token &&
            unit.region.site(object.first_token).offset == text.find("rows"), text);
    }

    // Frontend only. Two declarations share the same 256 MiB of dense
    // storage. The first additional element exceeds the TU budget.
    constexpr std::string_view full = "static const unsigned short a[1ULL << 27];\n"
                                      "static const unsigned short a[134217728];\n";
    const auto at_limit = pp::preprocess(session, full, file);
    const auto fits = analyze(at_limit.region);
    check(at_limit.diags.empty() && fits && fits->objects.size() == 1,
          "a repeated tentative definition consumes the storage budget only once");
    const auto excess = std::string(full) + "static const unsigned short b[1];";
    const auto over_limit = pp::preprocess(session, excess, file);
    const auto exhausted = analyze(over_limit.region);
    const auto* budget = exhausted ? nullptr : std::get_if<Problem>(&exhausted.error().failure);
    check(over_limit.diags.empty() && budget && *budget == Problem::static_array_budget_exceeded &&
          over_limit.region.site(exhausted.error().at.offset).offset == excess.rfind('1'),
          "diagnose the first bound exceeding the cumulative dense storage budget");

    // A typedef reserves no storage. The object consumes the aliased
    // extent exactly once, even when redeclared with a written bound.
    const auto remaining = (ast::u64{1} << 28) - 2 * target[ast::Builtin::unsigned_short].size;
    const auto alias_budget = [](ast::u64 count) {
      return std::format("typedef unsigned short Row[2]; static const unsigned char space[{}]; "
                         "static const Row rows; static const unsigned short rows[2];", count);
    };
    const auto exact = pp::preprocess(session, alias_budget(remaining), file);
    const auto charged = analyze(exact.region);
    check(exact.diags.empty() && charged && charged->objects.size() == 2, "charge the alias object once");
    const auto overflow = alias_budget(remaining + 1);
    const auto too_large = pp::preprocess(session, overflow, file);
    const auto denied = analyze(too_large.region);
    const auto* alias_error = denied ? nullptr : std::get_if<Problem>(&denied.error().failure);
    check(too_large.diags.empty() && alias_error && *alias_error == Problem::static_array_budget_exceeded &&
          too_large.region.site(denied.error().at.offset).offset == overflow.find("rows"), overflow);

    constexpr std::string_view conflict = "extern int rows[]; extern int rows[1+1]; int rows[2U]; int rows[1+2];";
    const auto conflict_source = pp::preprocess(session, conflict, file);
    const auto bad_bounds = analyze(conflict_source.region);
    const auto* bound_error = bad_bounds ? nullptr : std::get_if<Problem>(&bad_bounds.error().failure);
    check(bound_error && *bound_error == Problem::incompatible_object_type && bad_bounds.error().previous &&
          conflict_source.region.site(bad_bounds.error().at.offset).offset == conflict.rfind("rows") &&
          conflict_source.region.site(bad_bounds.error().previous->offset).offset ==
              conflict.find("rows", conflict.find(';')), "cite the first declaration that supplied a bound");

    for (const auto& [text, token, expected] : std::array{
             std::tuple{std::string_view{"static int rows[];"}, std::string_view{"["},
                        Problem::incomplete_internal_tentative_array},
             std::tuple{std::string_view{"static unsigned int rows[]; static unsigned int rows[3];"},
                        std::string_view{"["}, Problem::incomplete_internal_tentative_array},
             std::tuple{std::string_view{"static const unsigned short rows[1-2];"}, std::string_view{"1-2"},
                        Problem::invalid_object_array_bound},
             std::tuple{std::string_view{"static const unsigned short rows[18446744073709551615ULL];"},
                        std::string_view{"1844"}, Problem::object_array_bound_too_large},
             std::tuple{std::string_view{"extern const char *const rows[0];"}, std::string_view{"0"},
                        Problem::invalid_object_array_bound},
             std::tuple{std::string_view{"extern char *rows[18446744073709551615ULL];"}, std::string_view{"1844"},
                        Problem::object_array_bound_too_large},
             std::tuple{std::string_view{"int rows[0];"}, std::string_view{"0"}, Problem::invalid_object_array_bound},
             std::tuple{std::string_view{"int rows[-1];"}, std::string_view{"-"}, Problem::invalid_object_array_bound},
             std::tuple{std::string_view{"int rows[2 - 2];"}, std::string_view{"2 -"}, Problem::invalid_object_array_bound},
             std::tuple{std::string_view{"int n, rows[n];"}, std::string_view{"n]"},
                        Problem::unsupported_object_array_bound},
             std::tuple{std::string_view{"int rows[sizeof later]; int later;"}, std::string_view{"later]"},
                        Problem::unsupported_object_array_bound},
             std::tuple{std::string_view{"extern int data[]; int rows[sizeof data]; int data[3];"},
                        std::string_view{"data]"}, Problem::unsupported_object_array_bound},
             std::tuple{std::string_view{"int rows[18446744073709551615ULL];"}, std::string_view{"1844"},
                        Problem::object_array_bound_too_large},
         }) {
      const auto invalid = pp::preprocess(session, text, file);
      const auto rejected = analyze(invalid.region);
      const auto* reason = rejected ? nullptr : std::get_if<Problem>(&rejected.error().failure);
      check(reason && *reason == expected && !rejected.error().previous &&
            invalid.region.site(rejected.error().at.offset).offset == text.find(token), text);
    }

    // N3096 §6.2.7/4. The visible composite type changes at the
    // completing declaration, even when another omitted bound follows.
    for (const std::string_view text : {
             "int rows[] = {1, 2, 3}; extern int rows[]; unsigned long bytes(void) { return sizeof rows; }",
             "int rows[]; extern int rows[3]; unsigned long bytes(void) { return sizeof rows; }",
             "extern int rows[3]; int rows[]; unsigned long bytes(void) { return sizeof(rows); }",
             "extern int rows[]; extern int rows[3]; unsigned long bytes(void) { return sizeof rows; }",
             "int rows[3]; unsigned long bytes(void) { { int rows[2]; } return sizeof rows; }",
             "extern int rows[5]; unsigned long bytes(void) { int rows[3]; return sizeof rows; }"}) {
      const auto use = pp::preprocess(session, text, file);
      const auto sized = analyze(use.region);
      check(sized && sized->functions.size() == 1 && sized->functions.front().definition, text);
      if (!sized || sized->functions.size() != 1 || !sized->functions.front().definition) continue;
      const auto expr = returned_expression(in, *sized->functions.front().definition);
      check(in.ast.is<ast::Literal>(expr) &&
            in.ast.get<ast::Literal>(expr).value == ast::int_value(in, target, target.size_type, 12), text);
    }
    for (const std::string_view early : {
             "int rows[]; unsigned long bytes(void) { return sizeof rows; } extern int rows[3];",
             "int rows[]; unsigned long bytes(void) { return sizeof rows; } int rows[] = {1};"}) {
      const auto prior_use = pp::preprocess(session, early, file);
      const auto premature = analyze(prior_use.region);
      const auto* error = premature ? nullptr : std::get_if<c23::IntReturnBodyError>(&premature.error().failure);
      check(error && has_return_problem(*error, c23::IntExpressionProblem::incomplete_sizeof_type) &&
            prior_use.region.site(premature.error().at.offset).offset == early.find("rows;"), early);
    }

    for (const auto& [text, expected] : std::array{
             std::pair{std::string_view{"static const unsigned char rows[1]; static void rows[1];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"typedef void V; static const unsigned short rows[1]; static const V rows[1];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"static int rows[] = {1, 2}; extern int rows[3];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"typedef short Word; extern Word rows[3]; unsigned short rows[3];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"static int rows[3]; extern unsigned int rows[3];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"static int rows[3] = {}; extern int rows[] = {2};"},
                       Problem::duplicate_initialized_object},
             std::pair{std::string_view{"extern int rows[3]; static int rows[3];"},
                       Problem::unsupported_mixed_object_linkage},
             std::pair{std::string_view{"extern char *rows[2]; extern char *rows[02]; extern char *rows[3];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"extern char *rows[2]; extern const char *rows[2];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"extern char *rows[2]; extern char *const rows[2];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"extern char *volatile rows[2]; extern char *rows[2];"},
                       Problem::incompatible_object_type},
             std::pair{std::string_view{"extern const int rows[2]; const int rows[3];"}, Problem::incompatible_object_type},
             std::pair{std::string_view{"const char rows[]; extern char rows[2];"}, Problem::incompatible_object_type},
             std::pair{std::string_view{"int rows[2]; const int rows[] = {1};"}, Problem::incompatible_object_type},
             std::pair{std::string_view{"extern int rows; extern char *rows[2];"}, Problem::incompatible_object_type},
             std::pair{std::string_view{"extern char *rows[2]; extern int rows;"}, Problem::incompatible_object_type},
             std::pair{std::string_view{"extern char *rows[2]; int rows(void);"}, Problem::object_name_conflict},
             std::pair{std::string_view{"int rows[]; int rows;"}, Problem::incompatible_object_type},
             std::pair{std::string_view{"int rows; int rows[];"}, Problem::incompatible_object_type},
             std::pair{std::string_view{"int rows[]; int rows(void);"}, Problem::object_name_conflict},
             std::pair{std::string_view{"int rows[]; typedef int rows;"}, Problem::object_name_conflict},
             std::pair{std::string_view{"int rows(void); int rows[];"}, Problem::object_name_conflict},
             std::pair{std::string_view{"typedef int rows; int rows[];"}, Problem::object_name_conflict},
         }) {
      const auto conflicting = pp::preprocess(session, text, file);
      const auto rejected = analyze(conflicting.region);
      const auto* reason = rejected ? nullptr : std::get_if<Problem>(&rejected.error().failure);
      check(reason && *reason == expected && rejected.error().previous &&
            conflicting.region.site(rejected.error().at.offset).offset == text.rfind("rows") &&
            conflicting.region.site(rejected.error().previous->offset).offset == text.find("rows"), text);
    }
    // External tentative definitions complete at the end of the TU.
    // The implicit single element does not invent a written bound.
    using Kind = ast::Builtin;
    for (const auto& [text, kind, count] : std::array{
             std::tuple{"const unsigned short rows[3];", Kind::unsigned_short, 3},
             std::tuple{"const unsigned char rows[3];", Kind::unsigned_char, 3},
             std::tuple{"const int rows[];", Kind::int_, 1},
             std::tuple{"typedef const int Int; Int rows[];", Kind::int_, 1},
             std::tuple{"const char route[];", Kind::char_, 1}}) {
      const auto declaration = pp::preprocess(session, text, file);
      const auto unit = analyze(declaration.region);
      check(declaration.diags.empty() && unit && unit->objects.size() == 1, text);
      if (!unit || unit->objects.size() != 1) continue;
      const auto& object = unit->objects.front();
      const auto element = ast::builtin(in, kind, ast::Cv::const_);
      const auto size = ast::int_value(in, target, target.size_type, count);
      check(object.linkage == ast::Linkage::external && object.first_tentative == object.first_token &&
            !object.initializer && object.first_bound.has_value() == (count == 3) &&
            in.canonical(object.type) == ast::array_of(in, target, element, size), text);
    }
    for (const auto& [text, token] : std::array{
             std::pair{"volatile unsigned short rows[3];", "["},
             std::pair{"const volatile int rows[3];", "["}}) {
      const auto outside = pp::preprocess(session, text, file);
      const auto rejected = analyze(outside.region);
      const auto* reason = rejected ? nullptr : std::get_if<Problem>(&rejected.error().failure);
      check(reason && *reason == Problem::unsupported_declarator &&
            outside.region.site(rejected.error().at.offset).offset == std::string_view(text).find(token), text);
    }
    constexpr std::string_view element =
        "extern int rows[]; unsigned long bytes(void) { return sizeof rows[0]; } int rows[];";
    const auto use = pp::preprocess(session, element, file);
    const auto sized = analyze(use.region);
    check(sized && sized->objects.size() == 1 && sized->objects.front().type == complete &&
          sized->functions.size() == 1 && sized->functions.front().definition, element);
    if (sized && sized->functions.size() == 1 && sized->functions.front().definition) {
      const auto expr = returned_expression(in, *sized->functions.front().definition);
      check(in.ast.is<ast::Literal>(expr) &&
            in.ast.get<ast::Literal>(expr).value == ast::int_value(in, target, target.size_type, 4),
            "sizeof an element of the incomplete array uses int layout without reading storage");
    }
    for (const auto operand : {"rows", "(rows)"}) {
      const auto text = std::format("int rows[]; int read(void) {{ return sizeof {}; }}", operand);
      const auto prior = pp::preprocess(session, text, file);
      const auto rejected = analyze(prior.region);
      const auto* body = rejected ? nullptr : std::get_if<c23::IntReturnBodyError>(&rejected.error().failure);
      check(body && has_return_problem(*body, c23::IntExpressionProblem::incomplete_sizeof_type) &&
            prior.region.site(rejected.error().at.offset).offset == text.rfind(operand),
            "sizeof before the end of the TU cannot observe the later one-element completion");
    }
  }
}

// N3096 §§6.2.5, 6.2.7, 6.3.2.1 and 6.9.2. Compatible declarations
// describe one object. Reading it preserves its exact type before promotion.
void typed_file_objects() {
  using B = ast::Builtin;
  const auto& target = ast::x86_64_linux;
  constexpr auto file = "/c23-unit/typed-object.c";
  constexpr ast::ItemId item{1};
  ast::Interners in;
  HeaderHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  std::pmr::monotonic_buffer_resource arena;
  for (const auto& [spelling, kind] : std::array{
           std::pair{"bool", B::bool_}, std::pair{"_Bool", B::bool_}, std::pair{"char", B::char_},
           std::pair{"signed char", B::signed_char}, std::pair{"unsigned char", B::unsigned_char},
           std::pair{"signed short int", B::short_}, std::pair{"unsigned short", B::unsigned_short},
           std::pair{"signed", B::int_}, std::pair{"unsigned", B::unsigned_int}, std::pair{"long", B::long_},
           std::pair{"unsigned long", B::unsigned_long}, std::pair{"long long", B::long_long},
           std::pair{"unsigned long long", B::unsigned_long_long}}) {
    // N3096 §§6.3.1.2–3 and 6.7.10. A typedef and its underlying spelling
    // share both the element conversion and the composite array bound.
    const auto arrays = std::format(
        "typedef {0} T; typedef T Word; static {0} rows[3]; extern Word rows[] = {{-1, 65538}}; "
        "Word data[] = {{-1, 65538}}; extern {0} data[2]; T bare[];", spelling);
    const auto source = pp::preprocess(session, arrays, file);
    const auto parsed = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item,
                                                       source.region, &arena);
    check(source.diags.empty() && parsed && parsed->objects.size() == 3, arrays);
    if (parsed && parsed->objects.size() == 3) {
      const auto element = ast::builtin(in, kind);
      const auto array = [&](unsigned count) {
        return ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, count));
      };
      const auto& bare = parsed->objects.back();
      check(in.canonical(bare.type) == array(1) && !bare.initializer && !bare.first_bound &&
            bare.first_tentative == bare.first_token, arrays);
      for (unsigned i = 0; i < 2; ++i) {
        const auto& entry = parsed->objects[i];
        const auto count = i ? 2u : 3u;
        const auto definition = arrays.find(i ? "data[] =" : "rows[] =");
        check(in.canonical(entry.type) == array(count) && entry.first_bound == entry.first_token &&
              entry.linkage == (i ? ast::Linkage::external : ast::Linkage::internal) &&
              (i ? !entry.first_tentative : entry.first_tentative == entry.first_token) && entry.initializer &&
              source.region.site(entry.initializer->definition_token).offset == definition, arrays);
        if (!entry.initializer) continue;
        const auto init = entry.initializer->value;
        const bool aggregate = init != ast::ConstId::none && in.values.is<ast::VAggregate>(init);
        check(aggregate, arrays);
        if (!aggregate) continue;
        const auto value = in.values.get<ast::VAggregate>(init);
        const auto elems = in.seqs.elements(value.elems);
        check(in.canonical(value.type) == array(count) && elems.size() == count &&
              elems[0] == ast::int_value(in, target, element, kind == B::bool_ ? 1 : -1) &&
              elems[1] == ast::int_value(in, target, element, kind == B::bool_ ? 1 : 65538) &&
              (i || elems[2] == ast::int_value(in, target, element, 0)), arrays);
      }
    }
    const auto text = std::format("typedef {} T; extern T sample; {} read(void) {{ return sample; }} "
                                  "{} sample; T sample; extern {} sample;", spelling, spelling, spelling, spelling);
    const auto input = pp::preprocess(session, text, file);
    const auto tu = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item,
                                                   input.region, &arena);
    check(input.diags.empty() && tu && tu->objects.size() == 1 && tu->functions.size() == 1 &&
          tu->functions.front().definition, text);
    if (!tu || tu->objects.size() != 1 || tu->functions.size() != 1 || !tu->functions.front().definition) continue;
    const auto& object = tu->objects.front();
    const auto type = ast::builtin(in, kind);
    check(in.same_type(object.type, type) && !object.initializer && object.first_tentative &&
          input.region.site(object.first_token).offset == text.find("sample") &&
          input.region.site(*object.first_tentative).offset == text.find("sample", text.find('}')), text);
    const auto result = returned_expression(in, *tu->functions.front().definition);
    check(in.ast.is<ast::ImplicitConversion>(result), text);
    if (!in.ast.is<ast::ImplicitConversion>(result)) continue;
    const auto load = in.ast.get<ast::ImplicitConversion>(result);
    check(load.conversion == ast::ConversionKind::lvalue_to_rvalue && in.same_type(load.info.type, type) &&
          in.ast.is<ast::DeclRef>(load.operand.id), text);
    if (!in.ast.is<ast::DeclRef>(load.operand.id)) continue;
    const auto ref = in.ast.get<ast::DeclRef>(load.operand.id);
    check(ref.entity == object.entity && in.same_type(ref.info.type, type) &&
          ref.info.category == ast::ValueCategory::lvalue, text);
  }

  // N3096 §§6.2.2, 6.7.6.1 and 6.9.2. Each declarator adds its own
  // pointer and qualifiers. Only the scalar has an explicit initializer.
  constexpr std::string_view mixed =
      "typedef int *P; extern P first; int *first, scalar = 5, *const fixed, data[2], *last; "
      "extern const P fixed; P last; int use(void) { first = &scalar; *first = 7; return *first; }";
  const auto list = pp::preprocess(session, mixed, file);
  const auto group = c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file), item,
                                                   list.region, &arena);
  check(list.diags.empty() && group && group->objects.size() == 5 &&
        group->functions.size() == 1 && group->functions.front().definition, mixed);
  if (group && group->objects.size() == 5) {
    const auto integer = ast::builtin(in, B::int_);
    const auto pointer = ast::pointer_to(in, integer);
    const auto array = ast::array_of(in, target, integer, ast::int_value(in, target, target.size_type, 2));
    const std::array types{pointer, integer, ast::with_cv(pointer, ast::Cv::const_), array, pointer};
    constexpr std::array names{"first", "scalar", "fixed", "data", "last"};
    std::set<ast::EntityId> entities;
    for (unsigned i = 0; i < types.size(); ++i) {
      const auto& entry = group->objects[i];
      check(entry.linkage == ast::Linkage::external && in.canonical(entry.type) == types[i] &&
            entry.entity != ast::EntityId::none && entities.insert(entry.entity).second &&
            list.region.site(entry.first_token).offset == mixed.find(names[i]) &&
            entry.first_bound.has_value() == (i == 3), mixed);
      if (i == 1) {
        check(!entry.first_tentative && entry.initializer &&
              entry.initializer->value == ast::int_value(in, target, integer, 5), mixed);
      } else {
        check(!entry.initializer && entry.first_tentative &&
              list.region.site(*entry.first_tentative).offset == mixed.find(names[i], mixed.find("*first")), mixed);
      }
    }
  }

  constexpr std::string_view pointers =
      "typedef const void *Handle; extern Handle shared; static const int *const hidden; "
      "extern const int *const hidden; const int *read(void) { return hidden; }";
  const auto declarations = pp::preprocess(session, pointers, file);
  const auto bind = [&](ast::Fp128 owner) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, owner, item,
                                         declarations.region, &arena);
  };
  const auto a = bind(ast::seed(file));
  const auto b = bind(ast::seed("/c23-unit/other.c"));
  check(declarations.diags.empty() && a && b && a->objects.size() == 2 && b->objects.size() == 2, pointers);
  if (a && b && a->objects.size() == 2 && b->objects.size() == 2) {
    const auto& shared = a->objects[0];
    const auto& hidden = a->objects[1];
    const auto result = ast::pointer_to(in, ast::builtin(in, B::int_, ast::Cv::const_));
    const auto frozen = ast::with_cv(result, ast::Cv::const_);
    check(in.canonical(shared.type) == ast::pointer_to(in, ast::builtin(in, B::void_, ast::Cv::const_)) &&
          shared.linkage == ast::Linkage::external && shared.entity == b->objects[0].entity &&
          !shared.first_tentative && !shared.initializer, pointers);
    check(in.canonical(hidden.type) == frozen && hidden.linkage == ast::Linkage::internal &&
          hidden.entity != b->objects[1].entity && hidden.first_tentative == hidden.first_token &&
          !hidden.initializer && a->functions.size() == 1 && a->functions.front().definition, pointers);
    if (a->functions.size() == 1 && a->functions.front().definition) {
      const auto id = returned_expression(in, *a->functions.front().definition);
      const auto load = in.ast.get<ast::ImplicitConversion>(id);
      const auto ref = in.ast.get<ast::DeclRef>(load.operand.id);
      check(load.conversion == ast::ConversionKind::lvalue_to_rvalue && load.info.type == result &&
            ref.info.type == frozen && ref.entity == hidden.entity, pointers);
    }
  }

  // N3096 §§6.2.2 and 6.9.2. The later extern inherits the visible
  // internal declaration, even when it provides the initializer.
  constexpr std::string_view text =
      "typedef int Count; static Count sample; extern int sample = 7; static int sample; "
      "extern Count sample; extern int shared; int read(void) { return sample; }";
  const auto input = pp::preprocess(session, text, file);
  const auto analyze = [&](ast::Fp128 owner) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, owner, item, input.region, &arena);
  };
  const auto left = analyze(ast::seed(file));
  const auto right = analyze(ast::seed("/c23-unit/other.c"));
  check(input.diags.empty() && left && right && left->objects.size() == 2 && right->objects.size() == 2, text);
  if (!left || !right || left->objects.size() != 2 || right->objects.size() != 2) return;
  check(left->objects[0].entity != right->objects[0].entity &&
        left->objects[1].entity == right->objects[1].entity &&
        left->objects[1].linkage == ast::Linkage::external, "only the external declaration spans both owners");
  for (const auto* unit : {&*left, &*right}) {
    const auto& object = unit->objects.front();
    check(object.linkage == ast::Linkage::internal && object.first_tentative == object.first_token &&
          input.region.site(object.first_token).offset == text.find("sample") && object.initializer &&
          input.region.site(object.initializer->definition_token).offset == text.find("sample =") &&
          object.initializer->value == ast::int_value(in, target, ast::builtin(in, B::int_), 7), text);
    check(unit->functions.size() == 1 && unit->functions.front().definition, text);
    if (unit->functions.size() != 1 || !unit->functions.front().definition) continue;
    const auto result = returned_expression(in, *unit->functions.front().definition);
    const auto read = in.ast.get<ast::ImplicitConversion>(result);
    check(in.ast.get<ast::DeclRef>(read.operand.id).entity == object.entity,
          "the same input tokens bind the read to the current owner's object");
  }
}

// N3096 §§6.2.1, 6.7, 6.7.6.3 and 6.9.1. A parameter name
// stops hiding a typedef at the end of its function declarator.
void prototype_declarator_lists() {
  constexpr auto file = "/c23-unit/prototype-lists.c";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena);
  };
  constexpr std::string_view text =
      "typedef int T; static int seed = 1, left(int T, int n), *slot = &seed, *right(T), tail, left(T, T); "
      "int use(void) { return left(seed, tail); } "
      "int *right(int n) { return slot; } int left(int x, int y) { return x + y; }";
  const auto input = pp::preprocess(text, file);
  const auto unit = analyze(input.region);
  check(input.diags.empty() && unit && unit->objects.size() == 3 && unit->functions.size() == 6, text);
  if (unit && unit->objects.size() == 3 && unit->functions.size() == 6) {
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto pointer = ast::pointer_to(in, integer);
    const auto& objects = unit->objects;
    const auto& functions = unit->functions;
    constexpr std::array names{"seed =", "slot =", "tail,"};
    for (unsigned i = 0; i < names.size(); ++i) {
      check(objects[i].linkage == ast::Linkage::internal && objects[i].type == (i == 1 ? pointer : integer) &&
            input.region.site(objects[i].first_token).offset == text.find(names[i]), text);
    }
    const auto base = in.intern_value(ast::VEntity{objects[0].entity});
    const auto path = in.intern_seq(std::span<const ast::u32>{});
    check(objects[1].initializer && objects[1].initializer->value == in.intern_value(ast::VLvalue{base, path, 0}) &&
          objects[2].first_tentative == objects[2].first_token, text);
    constexpr std::array starts{"left(int", "*right(", "left(T"};
    constexpr std::array ends{", *slot", ", tail", "; int use"};
    for (unsigned i : {0u, 1u, 2u}) {
      const auto& proto = functions[i];
      check(input.region.site(proto.begin).offset == text.find(starts[i]) &&
            input.region.site(proto.end - 1).offset == text.find(ends[i]), text);
      const auto& definition = functions[i == 1 ? 4 : 5];
      check(!proto.definition && proto.declaration.storage == ast::Storage::static_ &&
            proto.declaration.linkage == ast::Linkage::internal && definition.definition &&
            proto.written_return_type == (i == 1 ? pointer : integer) &&
            proto.declaration.type == definition.declaration.type &&
            proto.declaration.entity == definition.declaration.entity && proto.group.first == definition.group.first &&
            input.region.site(proto.group.first.at.offset).offset == text.find(i == 1 ? "right(" : "left("), text);
    }
    check(functions[3].definition && in.ast.get<ast::Call>(returned_expression(in, *functions[3].definition)).function ==
          functions[0].declaration.entity, text);
  }
}

// #3645. Adapt 722476a11 and 74c117635. Reconcile C linkage under
// N3096 §§6.2.2, 6.7.4 and 6.9 before admitting the GNU extension.
void gnu_always_inline_prefixes() {
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  HeaderHost host;
  constexpr auto path = "/c23-unit/always-inline.c";
  constexpr ast::ItemId item{1};
  constexpr std::string_view source =
      "#define FAST static __inline__ __attribute__((__always_inline__))\n"
      "static int inherited(int value);\n"
      "FAST int macro_body(int value) { return value; }\n"
      "extern __inline __attribute__((always_inline())) int inherited(int value) { return value; }\n"
      "static inline int __attribute__((always_inline)) after_type(int value) { return value; }\n"
      "int caller(void) { return macro_body(42); }\n"
      "int trailing(int *value) __attribute__((nonnull(1), nothrow));\n";
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    pp::Session session(host, config);
    std::pmr::monotonic_buffer_resource arena;
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, ast::seed(path), item, region, &arena);
    };
    const auto input = pp::preprocess(session, source, path);
    const auto parsed = analyze(input.region);
    check(input.diags.empty() && parsed && parsed->functions.size() == 6,
          "accept all admitted GNU prefix spellings along with existing prototype attributes");
    if (parsed && parsed->functions.size() == 6) {
      const auto& functions = parsed->functions;
      const std::array expected_sites{source.find("FAST int"), source.find("always_inline()"),
                                      source.rfind("always_inline")};
      const std::array widths{1u, 3u, 1u};
      for (std::size_t index = 0; index < widths.size(); ++index) {
        const auto& function = functions[index + 1];
        const auto attributes = in.seqs.elements(function.declaration.attributes);
        check(function.definition && function.gnu_always_inline_token && attributes.size() == 1 &&
              function.declaration.linkage == ast::Linkage::internal &&
              (function.declaration.flags & sema::decl_flag::inline_) == 0,
              "record the prefix on an internal definition without setting C++ inline flags");
        if (!function.gnu_always_inline_token || attributes.size() != 1) continue;
        const auto token = *function.gnu_always_inline_token;
        const auto node = attributes.front();
        if (!in.ast.is<ast::Attribute>(node)) {
          check(false, "publish the GNU prefix as an attribute node");
          continue;
        }
        const auto attr = in.ast.get<ast::Attribute>(node);
        check(in.names.spelling(attr.scope) == "gnu" &&
              in.names.spelling(attr.name) == input.region.spelling(input.region.tokens[token]) &&
              in.ast.children(attr.args).empty() && in.ast.width(node) == widths[index] &&
              input.region.site(token).offset == expected_sites[index] &&
              (input.region.locs[token].expansion != 0) == (index == 0),
              "preserve the written name, optional empty parentheses and macro or physical site");
      }
      check(functions[0].declaration.entity == functions[2].declaration.entity &&
            functions[0].declaration.type == functions[2].declaration.type &&
            functions[2].declaration.storage == ast::Storage::extern_,
            "the annotated extern inline definition inherits the earlier static declaration");
      const auto plain = pp::preprocess(session, "static inline int macro_body(int value) { return value; }", path);
      const auto comparison = analyze(plain.region);
      check(plain.diags.empty() && comparison && comparison->functions.size() == 1 &&
            comparison->functions.front().declaration.entity == functions[1].declaration.entity &&
            comparison->functions.front().declaration.type == functions[1].declaration.type &&
            comparison->functions.front().declaration.flags == functions[1].declaration.flags &&
            !comparison->functions.front().gnu_always_inline_token,
            "removing the annotation preserves C entity identity, type and flags");
      if (functions[4].definition) {
        const auto call = returned_expression(in, *functions[4].definition);
        check(in.ast.is<ast::Call>(call) && in.ast.get<ast::Call>(call).function == functions[1].declaration.entity,
              "retain the native direct call to the attributed definition");
      } else {
        check(false, "retain the calling definition");
      }
      check(!functions[5].gnu_always_inline_token && functions[5].gnu_nothrow_tokens.size() == 1 &&
            functions[5].gnu_nonnull_tokens.size() == 1,
            "leave trailing nothrow and nonnull on their existing prototype path");
    }

    using enum c23::TranslationUnitProblem;
    const auto reject = [&](std::string_view text, c23::TranslationUnitProblem reason, std::string_view anchor) {
      const auto input = pp::preprocess(session, text, path);
      const auto invalid = analyze(input.region);
      const auto* problem = invalid ? nullptr : std::get_if<c23::TranslationUnitProblem>(&invalid.error().failure);
      check(input.diags.empty() && problem && *problem == reason &&
            input.region.site(invalid.error().at.offset).offset == text.find(anchor), text);
    };
    reject("static inline __attribute__((always_inline(7))) int f(void) { return 1; }",
           gnu_always_inline_arguments, "7");
    reject("static inline __attribute__((__always_inline__(0))) int f(void) { return 1; }",
           gnu_always_inline_arguments, "0");
    reject("static inline __attribute__((always_inline) int f(void) { return 1; }",
           invalid_gnu_function_attribute, "int f");
    reject("static inline __attribute__((always_inline, used)) int f(void) { return 1; }",
           unsupported_gnu_always_inline_position, ",");
    reject("static inline __attribute__((always_inline())) __attribute__((always_inline)) int f(void) { return 1; }",
           unsupported_gnu_always_inline_position, "__attribute__((always_inline))");
    reject("static inline __attribute__((always_inline)) int f(void);",
           unsupported_gnu_always_inline_position, "__attribute__");
    reject("static inline int f(void) __attribute__((always_inline));",
           unsupported_gnu_always_inline_position, "always_inline");
    reject("static __attribute__((__always_inline__)) int f(void) { return 1; }",
           unsupported_gnu_always_inline_position, "__attribute__");
    reject("inline __attribute__((always_inline)) int f(void) { return 1; }",
           unsupported_gnu_always_inline_position, "__attribute__");
    reject("static inline __attribute__((always_inline)) int first(void), second(void);",
           unsupported_gnu_always_inline_position, "__attribute__");
    reject("static __attribute__((always_inline)) int object;",
           unsupported_gnu_always_inline_position, "__attribute__");
    reject("static inline __attribute__((nothrow)) int f(void) { return 1; }",
           unsupported_declaration_specifier, "__attribute__");
  }
}

// N3096 §§6.2.2, 6.7.4 and 6.9, N3220 §§6.7.5 and 6.9.1. See #3610.
void internal_inline_declarations() {
  ast::Interners in;
  const auto& target = ast::x86_64_linux;
  const auto owner = ast::seed("/c23-unit/inline.c");
  const ast::ItemId item{1};
  pp::DiskHost host;
  std::pmr::monotonic_buffer_resource arena;
  constexpr auto path = "/c23-unit/inline.c";
  constexpr std::string_view input =
      "static inline int counter(void);\n"
      "int read_counter(void) { return counter(); }\n"
      "extern inline int counter(void) { return 25; }\n"
      "inline static __inline__ int unused(void);\n"
      "static int other(void);\n"
      "int __inline other(void) { return 17; }\n";
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &target;
    pp::Session session(host, config);
    const auto analyze = [&](const pp::Region& region) {
      return c23::analyze_translation_unit(in, target, mode, owner, item, region, &arena, std::nullopt, true);
    };
    const auto parsed = pp::preprocess(session, input, path);
    const auto accepted = analyze(parsed.region);
    check(parsed.diags.empty() && accepted && accepted->functions.size() == 6,
          "accept effective internal inline, an unused repeated declaration and a late definition");
    if (accepted && accepted->functions.size() == 6) {
      const auto& functions = accepted->functions;
      const auto& first = functions[0];
      const auto& definition = functions[2];
      const auto& repeated = functions[3];
      const auto& inherited = functions[5];
      check(first.declaration.entity == definition.declaration.entity &&
            first.declaration.type == definition.declaration.type && first.group.first == definition.group.first &&
            definition.group.definition && inherited.group.definition && !repeated.group.definition &&
            first.declaration.storage == ast::Storage::static_ && definition.declaration.storage == ast::Storage::extern_ &&
            inherited.declaration.storage == ast::Storage::none &&
            functions[4].declaration.entity == inherited.declaration.entity,
            "retain written storage and the original C binding and canonical type");
      check(std::ranges::all_of(std::array{0u, 2u, 3u, 4u, 5u}, [&](unsigned index) {
        const auto& declaration = functions[index].declaration;
        return declaration.linkage == ast::Linkage::internal && (declaration.flags & sema::decl_flag::inline_) == 0;
      }), "ordinary internal native binding does not acquire C++ inline flags");
      check(first.inline_tokens().size() == 1 && definition.inline_tokens().size() == 1 &&
            parsed.region.site(first.inline_tokens().front()).offset == input.find("inline int counter") &&
            parsed.region.site(definition.inline_tokens().front()).offset == input.rfind("inline int counter") &&
            functions[1].inline_tokens().empty() && functions[4].inline_tokens().empty(),
            "retain inline per declaration independently of prior storage or a shared function entity");
      check(repeated.inline_tokens().size() == 2 &&
            parsed.region.site(repeated.inline_tokens()[0]).offset == input.find("inline static __inline__") &&
            parsed.region.site(repeated.inline_tokens()[1]).offset == input.find("__inline__") &&
            inherited.inline_tokens().size() == 1 &&
            parsed.region.site(inherited.inline_tokens().front()).offset == input.find("__inline other"),
            "retain repeated inline tokens and both GNU spellings at their written offsets");
      if (functions[1].definition) {
        const auto call = returned_expression(in, *functions[1].definition);
        check(in.ast.is<ast::Call>(call) && in.ast.get<ast::Call>(call).function == first.declaration.entity,
              "bind the earlier call to the TU-local function defined later");
      } else {
        check(false, "publish the earlier calling definition");
      }
    }

    using enum c23::TranslationUnitProblem;
    const auto reject = [&](std::string_view text, c23::TranslationUnitProblem reason, std::string_view anchor,
                            std::string_view previous = {}) {
      const auto bad = pp::preprocess(session, text, path);
      const auto rejected = analyze(bad.region);
      const auto* problem = rejected ? nullptr : std::get_if<c23::TranslationUnitProblem>(&rejected.error().failure);
      check(bad.diags.empty() && problem && *problem == reason &&
            bad.region.site(rejected.error().at.offset).offset == text.find(anchor), text);
      if (!previous.empty()) {
        check(!rejected && rejected.error().previous &&
              bad.region.site(rejected.error().previous->offset).offset == text.find(previous),
              "diagnose the first corresponding internal declaration as well as its use");
      }
    };
    reject("static inline int missing(void); int f(void) { return missing(); }",
           missing_internal_function_definition, "missing();", "missing(void)");
    reject("static int missing(void); extern inline int missing(void); int f(void) { return missing(); }",
           missing_internal_function_definition, "missing();", "missing(void)");
    reject("static inline int missing(void); int f(void) { if (0) return missing(); return 0; }",
           missing_internal_function_definition, "missing();", "missing(void)");
    reject("inline int main(void);", hosted_inline_main, "inline");
    reject("static inline int main(void) { return 0; }", hosted_inline_main, "inline");
    reject("inline int outside(void) { return 11; }", unsupported_external_inline, "inline");
    reject("extern inline int outside(void) { return 11; }", unsupported_external_inline, "inline");
    reject("inline int object;", inline_requires_function, "inline");
    reject("static int inline first, second;", inline_requires_function, "inline");
    reject("typedef inline int T, U;", inline_requires_function, "inline");
    reject("static inline int left(void), object;", inline_requires_function, "inline");
    constexpr std::string_view pair = "static inline int left(void), right(void);";
    const auto list = pp::preprocess(session, pair, path);
    const auto both = analyze(list.region);
    check(list.diags.empty() && both && both->functions.size() == 2 &&
          list.region.site(both->functions[0].begin).offset == pair.find("static") &&
          list.region.site(both->functions[0].end - 1).offset == pair.find(',') &&
          list.region.site(both->functions[1].begin).offset == pair.find("right") &&
          list.region.site(both->functions[1].end - 1).offset == pair.find(';') &&
          both->functions[0].inline_tokens().size() == 1 &&
          std::ranges::equal(both->functions[0].inline_tokens(), both->functions[1].inline_tokens()) &&
          list.region.site(both->functions[1].inline_tokens().front()).offset == pair.find("inline"), pair);
    reject("inline typedef int Alias;", inline_requires_function, "inline");

    const auto freestanding = pp::preprocess(session, "static inline int main(void) { return 0; }", path);
    const auto entry = c23::analyze_translation_unit(in, target, mode, owner, item, freestanding.region, &arena);
    check(freestanding.diags.empty() && entry && entry->functions.size() == 1 &&
          entry->functions.front().declaration.linkage == ast::Linkage::internal,
          "the hosted inline restriction on main does not apply in a freestanding translation unit");

    constexpr std::string_view conflict = "static inline int f(int n); inline static long f(int n);";
    const auto conflicting = pp::preprocess(session, conflict, path);
    const auto mismatch = analyze(conflicting.region);
    const auto* error = mismatch ? nullptr : std::get_if<c23::FunctionDeclarationError>(&mismatch.error().failure);
    check(error && error->problem == c23::FunctionDeclarationProblem::incompatible_type &&
          conflicting.region.site(mismatch.error().at.offset).offset == conflict.rfind("f(int") &&
          mismatch.error().previous &&
          conflicting.region.site(mismatch.error().previous->offset).offset == conflict.find("f(int"),
          "diagnose an incompatible inline redeclaration at both original names");
  }
}

// N3096 §§5.1.2.2.1, 5.1.2.2.3 and 6.7.6.3. Entry selection
// uses the adjusted signature. The body retains both written parameter objects.
void hosted_main_arguments() {
  constexpr auto file = "/c23-unit/hosted-arguments.c";
  const auto& target = ast::x86_64_linux;
  ast::Interners in;
  std::pmr::monotonic_buffer_resource arena;
  const auto analyze = [&](const pp::Region& region, bool hosted) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, ast::seed(file),
                                         ast::ItemId{1}, region, &arena, std::nullopt, hosted);
  };
  const auto integer = ast::builtin(in, ast::Builtin::int_);
  const auto string = ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_));
  const auto vector = ast::pointer_to(in, string);
  const auto signature = ast::function_type(in, integer, std::array{integer, vector}, {.linkage = ast::LangLinkage::c});
  for (const auto& [parameters, frozen] : std::array{
           std::pair{"int argc, char **argv", false},
           std::pair{"int argc, char *argv[]", false},
           std::pair{"Count argc, Word argv[]", false},
           std::pair{"const Count argc, char **const argv", true},
           std::pair{"const int argc, Word argv[const]", true}}) {
    const auto text = std::format("typedef int Count; typedef char *Word; int main(int, char **); "
                                  "int main({}) {{ return argc; }}", parameters);
    const auto input = pp::preprocess(text, file);
    const auto unit = analyze(input.region, true);
    check(input.diags.empty() && unit && unit->functions.size() == 2 && unit->functions.back().definition, text);
    if (!unit || unit->functions.size() != 2 || !unit->functions.back().definition) continue;
    const auto& entry = unit->functions.back();
    const auto& function = in.types.get<ast::TFunction>(entry.declaration.type);
    check(entry.declaration.entity == unit->functions.front().declaration.entity &&
          entry.declaration.type == signature && c23::supported_main_signature(in, function, true) &&
          !c23::supported_main_signature(in, function, false), text);
    const auto slots = in.seqs.elements(entry.definition->body.locals);
    const auto written = in.seqs.elements(entry.declaration.params);
    const auto cv = frozen ? ast::Cv::const_ : ast::Cv::none;
    check(slots.size() == 2 && written.size() == 2 && slots[0].type == ast::with_cv(integer, cv) &&
          slots[1].type == ast::with_cv(vector, cv) && slots[0].name == written[0].name &&
          slots[1].name == written[1].name && in.names.spelling(slots[0].name) == "argc" &&
          in.names.spelling(slots[1].name) == "argv" && slots[0].flags == sema::local_flag::parameter &&
          slots[1].flags == sema::local_flag::parameter, text);
    const auto read = in.ast.get<ast::ImplicitConversion>(returned_expression(in, *entry.definition));
    check(read.conversion == ast::ConversionKind::lvalue_to_rvalue && read.info.type == integer &&
          in.ast.get<ast::LocalRef>(read.operand.id).local == 0, text);
  }

  constexpr std::string_view sentinel = "int main(int argc, char *argv[]) { return argv[argc] != 0; }";
  const auto tokens = pp::preprocess(sentinel, file);
  const auto accessed = analyze(tokens.region, true);
  check(tokens.diags.empty() && accessed && accessed->functions.size() == 1 &&
        accessed->functions.front().definition, sentinel);
  if (accessed && accessed->functions.size() == 1 && accessed->functions.front().definition) {
    const auto result = returned_expression(in, *accessed->functions.front().definition);
    const auto predicate = in.ast.get<ast::ImplicitConversion>(result);
    const auto compare = in.ast.get<ast::Binary>(predicate.operand.id);
    const auto load = in.ast.get<ast::ImplicitConversion>(compare.lhs.id);
    const auto deref = in.ast.get<ast::Unary>(load.operand.id);
    const auto add = in.ast.get<ast::Binary>(deref.operand.id);
    const auto base = in.ast.get<ast::ImplicitConversion>(add.lhs.id);
    const auto index = in.ast.get<ast::ImplicitConversion>(add.rhs.id);
    check(load.info.type == string && deref.op == ast::UnaryOp::deref &&
          add.op == ast::BinaryOp::add && add.info.type == vector &&
          in.ast.get<ast::LocalRef>(base.operand.id).local == 1 &&
          in.ast.get<ast::LocalRef>(index.operand.id).local == 0, sentinel);
  }

  constexpr std::string_view body = "int main(int count, char *arguments[]) {}";
  const auto input = pp::preprocess(body, file);
  const auto hosted = analyze(input.region, true);
  check(input.diags.empty() && hosted && hosted->functions.size() == 1 && hosted->functions.front().definition &&
        in.ast.get<ast::Compound>(hosted->functions.front().definition->body.tree).stmts.size == 0,
        "hosted entry fallthrough retains the empty source body");
  const auto freestanding = analyze(input.region, false);
  check(freestanding && freestanding->functions.size() == 1 && freestanding->functions.front().definition &&
        freestanding->functions.front().definition->body.discardable_fallthrough &&
        in.ast.get<ast::Compound>(freestanding->functions.front().definition->body.tree).stmts.size == 0,
        "freestanding main can reach its closing brace like any other C function");

  const auto candidates = pp::preprocess(
      "int empty(void); long result(int, char **); int one(int); int count(unsigned, char **); "
      "int single(int, char *); int deep(int, char ***); int bytes(int, unsigned char **); "
      "int frozen(int, const char **); int fixed(int, char *const *); "
      "int extra(int, char **, char **); int variable(int, char **, ...);", file);
  const auto types = analyze(candidates.region, true);
  check(candidates.diags.empty() && types && types->functions.size() == 11, "parse candidate entry signatures");
  if (types) {
    for (const auto& entry : types->functions) {
      const auto& function = in.types.get<ast::TFunction>(entry.declaration.type);
      const auto name = in.names.spelling(entry.name);
      check(c23::supported_main_signature(in, function, true) == (name == "empty") &&
            c23::supported_main_signature(in, function, false) == (name == "empty"), name);
    }
  }
}

}  // namespace

int main() {
  file_scope_assertions();
  body_enum_operands();
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    file_scope_enum_casts(*target);
  prototype_declarator_lists();
  internal_inline_declarations();
  gnu_always_inline_prefixes();
  hosted_main_arguments();
  direct_call_statements();
  sizeof_typedef_names();
  integer_typedef_casts();
  block_scalar_typedefs();
  grouped_object_declarators();
  gnu_pure_prototypes();
  gnu_const_prototypes();
  gnu_warn_unused_result_prototypes();
  gnu_noreturn_prototypes();
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    record_typedef_parameters(*target);
    record_null_comparisons(*target);
    file_scope_record_value_prototypes(*target);
  }
  nested_pointer_objects();
  block_extern_objects();
  for_storage_declarations();
  wide_forwarding();
  static_table_initializers();
  fixed_file_matrices();
  static_array_designators();
  automatic_array_designators();
  fixed_array_addresses();
  array_conditional_profiles();
  local_row_pointers();
  automatic_matrix_objects();
  computed_automatic_array_bounds();
  automatic_array_aliases();
  file_scope_word_mode_typedefs();
  gnu_external_declaration_prefix();
  file_scope_va_list_aliases();
  file_scope_function_type_typedefs();
  file_scope_function_pointer_members();
  function_pointer_typedefs();
  pointer_array_typedefs();
  record_definitions();
  multiple_member_declarators();
  record_array_bounds();
  fixed_array_typedefs();
  fixed_parameter_array_limits();
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin,
                            &ast::wasm32_unknown, &ast::wasm64_unknown, &ast::wasm32_wasip1, &ast::wasm64_wasip1})
    file_scope_fixed_enums(*target);
  anonymous_enum_definitions();
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    file_scope_enum_typedefs(*target);
  fixed_matrix_parameters();
  file_scope_string_arrays();
  file_array_bound_token_budget();
  file_scope_tentative_int_arrays();
  typed_file_objects();
  static_local_objects();
  block_static_sizeof();
  static_pointer_objects();
  file_pointer_addresses();
  file_nested_pointers();
  static_pointer_decay();
  static_address_offsets();
  static_pointer_tables();
  block_static_file_addresses();
  static_local_arrays();
  file_scope_initializers();
  pointer_results();
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      tagged_pointer_results(*target, mode);
      alias_pointer_results(*target, mode);
      grouped_prototype_names(*target, mode);
    }
  ast::Interners in;
  const auto& target = ast::x86_64_linux;
  const ast::ItemId item{1};
  const auto owner = ast::seed("/c23-unit/source.c");
  const auto other_owner = ast::seed("/c23-unit/other.c");
  std::pmr::monotonic_buffer_resource arena;
  auto analyze = [&](const pp::Region& region, ast::Fp128 tu) {
    return c23::analyze_translation_unit(in, target, ast::Compatibility::spec, tu, item, region, &arena)
        .transform(function_declarations);
  };

  HeaderHost host;
  pp::Config config;
  config.target = &target;
  pp::Session session(host, config);

  const auto result_cv = pp::preprocess(session, "const int probe(void);\nint probe(void);\n", "/c23-unit/result-cv.c");
  check(result_cv.diags.empty(), "preprocess both result spellings from one source");
  const ast::Loc first_cv{item, 2};
  const ast::Loc second_cv{item, 8};
  for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    const auto redeclared = c23::analyze_translation_unit(in, target, mode, owner, item, result_cv.region, &arena)
                                .transform(function_declarations);
    if (mode == ast::Compatibility::clang) {
      const auto* conflict = redeclared ? nullptr : std::get_if<c23::FunctionDeclarationError>(&redeclared.error().failure);
      check(conflict && conflict->problem == c23::FunctionDeclarationProblem::incompatible_type &&
            redeclared.error().at == second_cv && redeclared.error().previous == first_cv,
            "Clang retains top-level result CV and diagnoses the second written prototype");
    } else {
      check(redeclared && redeclared->size() == 2 &&
            advances_prototype((*redeclared)[0].group, (*redeclared)[1].group, first_cv, second_cv),
            "spec and GCC retain the first prototype and advance the visible site to the second name");
    }
  }
  constexpr std::string_view source =
      "#include \"api.h\"\n"
      "extern int declaration_only(int left, long, ...);\n"
      "int provider() { return 052; }\n"
      "int helper(void) { return 7; }\n"
      "int main(void) { return 42; }\n";
  const auto preprocessed = pp::preprocess(session, source, "/c23-unit/source.c");
  const auto& region = preprocessed.region;
  check(preprocessed.diags.empty(), "preprocess the header and source");
  const auto parsed = analyze(region, owner);
  check(parsed && parsed->size() == 6, "keep three prototypes and three definitions in source order");
  if (!parsed || parsed->size() != 6) return unit::result("c23.translation_unit");

  const auto& provider_header = (*parsed)[0];
  const auto& helper_header = (*parsed)[1];
  const auto& declaration_only = (*parsed)[2];
  const auto& provider_definition = (*parsed)[3];
  const auto& helper_definition = (*parsed)[4];
  const auto& main_definition = (*parsed)[5];
  check(in.names.spelling(provider_header.name) == "provider" && !provider_header.definition &&
        !provider_header.group.definition && provider_header.declaration.storage == ast::Storage::extern_,
        "the prior extern provider remains a declaration");
  check(provider_definition.definition && provider_definition.group.definition &&
        provider_definition.group.identity == provider_header.group.identity &&
        provider_definition.group.first == provider_header.group.first &&
        provider_definition.declaration.entity == provider_header.declaration.entity &&
        in.same_type(provider_definition.declaration.type, provider_header.declaration.type),
        "the () definition shares the (void) header prototype identity, first site and canonical type");
  check(helper_definition.definition && helper_definition.group.definition &&
        helper_definition.group.identity == helper_header.group.identity &&
        helper_definition.declaration.entity == helper_header.declaration.entity &&
        helper_definition.declaration.linkage == ast::Linkage::internal &&
        helper_definition.declaration.storage == ast::Storage::none,
        "the later plain helper definition inherits the header's internal linkage");
  const auto params = in.seqs.elements(declaration_only.declaration.params);
  check(!declaration_only.definition && !declaration_only.group.definition && params.size() == 2,
        "a declaration-only typed prototype does not introduce a body");
  if (params.size() == 2) {
    check(in.names.spelling(params[0].name) == "left" && in.names.spelling(params[1].name).empty() &&
          ast::builtin_of(in, params[0].type) == ast::Builtin::int_ &&
          ast::builtin_of(in, params[1].type) == ast::Builtin::long_, "preserve written parameter types and names");
  }
  check(in.names.spelling(main_definition.name) == "main" && main_definition.definition &&
        main_definition.end == region.tokens.size() - 1 &&
        main_definition.declaration.linkage == ast::Linkage::external, "main's body ends before region EOF");
  using namespace sema::decl_flag;
  check(provider_header.declaration.flags == lang_c, "a C declaration publishes its language linkage bit");
  check(provider_definition.declaration.flags == (lang_c | definition) &&
        helper_definition.declaration.flags == (lang_c | definition),
        "C function definitions publish their language linkage and definition bits");
  check(declaration_only.declaration.flags == (lang_c | variadic),
        "a variadic C declaration publishes its language linkage and variadic bits");

  if (provider_definition.definition && provider_definition.group.definition) {
    const auto header_loc = region.locs[provider_header.group.first.at.offset];
    const auto definition_loc = region.locs[provider_definition.group.definition->at.offset];
    const auto body_loc = region.locs[provider_definition.definition->begin];
    check(region.files[header_loc.file] == "/c23-unit/api.h" && header_loc.offset == 11 &&
          region.files[definition_loc.file] == "/c23-unit/source.c" &&
          definition_loc.offset == source.find("provider") && body_loc.offset == source.find('{'),
          "prototype, definition and body retain distinct physical locations");
    const ast::Red red(in.ast, provider_definition.definition->body.tree, provider_definition.definition->begin);
    check(red.is<ast::Compound>() && red.end() == provider_definition.end &&
          red.find(red.offset() + 2, [&](const ast::Red& literal) {
            check(literal.is<ast::Literal>(), "body is the shared typed literal tree");
          }), "the body tree is positioned inside the full translation unit");
  }

  const auto other = pp::preprocess(session, "#include \"api.h\"\n", "/c23-unit/other.c");
  const auto other_tu = analyze(other.region, other_owner);
  check(other_tu && other_tu->size() == 2 && (*other_tu)[1].group.first == helper_header.group.first &&
        (*other_tu)[1].group.identity != helper_header.group.identity &&
        (*other_tu)[1].declaration.entity != helper_header.declaration.entity,
        "the same static header prototype has different TU-local identities");
  const auto edited = pp::preprocess(session,
      "#include \"api.h\"\nint provider(void) { return 9; }\n", "/c23-unit/source.c");
  const auto after_edit = analyze(edited.region, owner);
  check(after_edit && after_edit->size() == 3 && (*after_edit)[2].definition && provider_definition.definition &&
        (*after_edit)[2].declaration.entity == provider_definition.declaration.entity &&
        (*after_edit)[2].definition->body.tree != provider_definition.definition->body.tree,
        "changing and relocating a body preserves its declaration entity");

  constexpr std::string_view call_source =
      "#include \"call.h\"\n"
      "int c23_probe(int, int);\n"
      "int main(void) { return c23_probe(4, 7); }\n";
  const auto caller = pp::preprocess(session, call_source, "/c23-unit/caller.c");
  const auto caller_tu = analyze(caller.region, ast::seed("/c23-unit/caller.c"));
  check(caller.diags.empty() && caller_tu && caller_tu->size() == 3 && caller_tu->back().definition,
        "a real header prototype is visible when analyzing a call in the definition");
  if (caller_tu && caller_tu->size() == 3 && caller_tu->back().definition) {
    const auto& calling_definition = *caller_tu->back().definition;
    const auto call = in.ast.get<ast::Call>(returned_expression(in, calling_definition));
    const auto& header = caller_tu->front();
    const auto& redeclaration = (*caller_tu)[1];
    check(call.function == header.declaration.entity && call.function == redeclaration.declaration.entity,
          "the return calls the entity shared by the included prototype and its redeclaration");
    const auto arguments = in.ast.children(call.args);
    check(arguments.size() == 2, "the return call carries both original arguments");
    if (arguments.size() == 2) {
      const auto first = caller.region.locs[calling_definition.begin + 2 + arguments[0].at];
      const auto second = caller.region.locs[calling_definition.begin + 2 + arguments[1].at];
      check(first.offset == call_source.find('4') && second.offset == call_source.find('7'),
            "call arguments identify their own physical source bytes");
    }
  }
  {
    // A direct use requires a definition in this TU even on a branch that is never taken.
    // N3096 §6.9/3; N3220 §6.9.1/3; #3610.
    constexpr std::string_view path = "/c23-unit/internal-user.c";
    const std::string prefix = "#include \"internal.h\"\nextern int local_step(int);\n";
    constexpr std::string_view call = "int consumer(int value) { return local_step(value); }\n";
    const auto tu_owner = ast::seed(path);
    const auto with_definition = pp::preprocess(session,
        prefix + std::string(call) + "int local_step(int value) { return value + 1; }\n", path);
    const auto accepted = analyze(with_definition.region, tu_owner);
    check(with_definition.diags.empty() && accepted && accepted->size() == 5,
          "an internal call can precede its compatible definition");
    if (accepted && accepted->size() == 5) {
      const auto& first = accepted->front();
      const auto& unused = (*accepted)[1];
      const auto& use = (*accepted)[3];
      const auto& definition = accepted->back();
      const auto expression = use.definition ? returned_expression(in, *use.definition) : ast::NodeId::none;
      check(definition.definition && definition.group.definition && definition.group.first == first.group.first &&
                definition.declaration.linkage == ast::Linkage::internal &&
                definition.declaration.entity == first.declaration.entity && in.ast.is<ast::Call>(expression) &&
                in.ast.get<ast::Call>(expression).function == first.declaration.entity,
            "the forward call and later definition use the header's internal function entity");
      check(!unused.definition && !unused.group.definition && unused.declaration.linkage == ast::Linkage::internal,
            "the separate unused static prototype needs no definition");
    }

    const auto no_call = pp::preprocess(session, prefix + "int consumer(int value) { return value; }\n", path);
    const auto unused_tu = analyze(no_call.region, tu_owner);
    check(no_call.diags.empty() && unused_tu && unused_tu->size() == 4 && !unused_tu->front().group.definition,
          "even a redeclared static function needs no definition when it is unused");

    for (const std::string_view body : {call,
         std::string_view{"int consumer(int value) { if (0) return local_step(value); return value; }\n"},
         std::string_view{"int consumer(int value) { if (local_step(value)) return 1; return 0; }\n"},
         std::string_view{"int consumer(int value) { return 2 + local_step(value); }\n"},
         std::string_view{"int consumer(int value) { while (0) { value = 1; value = local_step(value); } return value; }\n"},
         std::string_view{"int consumer(int value) { int next = local_step(value); return next; }\n"},
         std::string_view{"int wrap(int); int consumer(int value) { return wrap(local_step(value)); }\n"}}) {
      const auto text = prefix + std::string(body);
      const auto input = pp::preprocess(session, text, path);
      const auto rejected = analyze(input.region, tu_owner);
      const auto at = [&](ast::Loc site, std::string_view file, std::size_t offset) {
        if (site.item != item || site.offset >= input.region.locs.size()) return false;
        const auto token = input.region.locs[site.offset];
        return token.file < input.region.files.size() && input.region.files[token.file] == file && token.offset == offset;
      };
      const auto* problem = rejected ? nullptr : std::get_if<c23::TranslationUnitProblem>(&rejected.error().failure);
      check(input.diags.empty() && problem && *problem == c23::TranslationUnitProblem::missing_internal_function_definition &&
                at(rejected.error().at, path, text.find("local_step(value)")) && rejected.error().previous &&
                at(*rejected.error().previous, internal_header, internal_prototypes.find("local_step")),
            "a missing internal definition is diagnosed at the call with a note at the first declaration");
    }
  }
  constexpr std::string_view address_source =
      "int read_local(const int *point) { return *point; }\n"
      "int main(void) { int saved = 42; return read_local(&saved); }\n";
  const auto address_input = pp::preprocess(session, address_source, "/c23-unit/address-caller.c");
  const auto address_tu = analyze(address_input.region, owner);
  check(address_input.diags.empty() && address_tu && address_tu->size() == 2 &&
        address_tu->front().definition && address_tu->back().definition,
        "an initialized local can supply a direct call to a pointer-reading definition");
  if (address_tu && address_tu->size() == 2 && address_tu->back().definition) {
    const auto& caller = *address_tu->back().definition;
    const auto locals = in.seqs.elements(caller.body.locals);
    const auto call = in.ast.get<ast::Call>(returned_expression(in, caller));
    check(locals.size() == 1 && locals[0].decl != ast::NodeId::none && in.names.spelling(locals[0].name) == "saved" &&
          call.function == address_tu->front().declaration.entity,
          "the address refers to storage owned by a completed local declaration in the same body");
  }
  // N3096 §§6.3.2.1 and 6.5.3.2. Address-of preserves the
  // designator's type and suppresses the ordinary lvalue conversion.
  auto address_config = config;
  address_config.standard = lex::SourceStandard::c23;
  pp::Session address_session(host, address_config);
  // The automatic object is already in scope in its initializer
  // (N3096 §6.2.1). Its address requires no read of its stored value.
  for (unsigned depth : {0u, 2u, 16u, 150u}) {
    const auto text = std::format("int present(int *); int f(int x) {{ {{ int x = present(&{}x{}); return x; }} }}",
                                  std::string(depth, '('), std::string(depth, ')'));
    const auto input = pp::preprocess(address_session, text, "/c23-unit/own-address.c");
    const auto tu = analyze(input.region, owner);
    if (depth == 150) {
      const auto* error = tu ? nullptr : std::get_if<c23::IntReturnBodyError>(&tu.error().failure);
      check(input.diags.empty() && error && has_return_problem(*error, c23::IntExpressionProblem::nested_too_deeply) &&
            input.region.site(error->token).offset < text.find('x', text.find('&')), text);
      continue;
    }
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (!tu || tu->size() != 2 || !tu->back().definition) continue;
    const auto& fn = *tu->back().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    check(slots.size() == 2 && slots[0].name == slots[1].name, text);
    if (slots.size() != 2) continue;
    const auto init = in.ast.get<ast::LocalVar>(slots[1].decl).init;
    const auto call = in.ast.get<ast::Call>(init.id);
    const auto args = in.ast.children(call.args);
    check(call.function == tu->front().declaration.entity && args.size() == 1, text);
    if (args.size() != 1) continue;
    const auto address = in.ast.get<ast::Unary>(args[0].id);
    const auto start = fn.begin + 2 + init.at + args[0].at;
    check(address.op == ast::UnaryOp::address_of && address.info.type == ast::pointer_to(in, slots[1].type) &&
          address.operand.at == 1 && in.ast.width(args[0].id) == 2 + 2 * depth &&
          input.region.site(start).offset == text.find('&'), text);
    auto id = address.operand.id;
    for (unsigned i = 0; i < depth; ++i) id = in.ast.get<ast::Paren>(id).operand.id;
    const auto ref = in.ast.get<ast::LocalRef>(id);
    check(ref.local == 1 && ref.info.type == slots[1].type && ref.info.category == ast::ValueCategory::lvalue &&
          input.region.site(start + 1 + depth).offset == text.find('x', text.find('&')), text);
  }
  for (const auto& [expression, name] : std::array{
           std::pair{"&(arg)", "arg"}, std::pair{"&*p", "p"}, std::pair{"&a[2]", "a"}}) {
    const auto text = std::format("int take(const int *); int f(const int arg) {{ const int *p = nullptr; "
                                  "const int a[] = {{1,2}}; return take({}); }}", expression);
    const auto input = pp::preprocess(address_session, text, "/c23-unit/address.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (!tu || tu->size() != 2 || !tu->back().definition) continue;
    const auto& fn = *tu->back().definition;
    const auto ret = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts).back();
    const auto result = in.ast.get<ast::Return>(ret.id).value;
    const auto args = in.ast.children(in.ast.get<ast::Call>(result.id).args);
    check(args.size() == 1 && args[0].at == 2 && in.ast.is<ast::Unary>(args[0].id), text);
    if (args.size() != 1 || !in.ast.is<ast::Unary>(args[0].id)) continue;
    const auto at = fn.begin + ret.at + result.at + args[0].at;
    const auto address = in.ast.get<ast::Unary>(args[0].id);
    const auto type = ast::builtin(in, ast::Builtin::int_, ast::Cv::const_);
    check(address.op == ast::UnaryOp::address_of && address.info.type == ast::pointer_to(in, type) &&
          address.info.category == ast::ValueCategory::prvalue && address.operand.at == 1 &&
          input.region.site(at).offset == text.find('&'), text);
    if (std::string_view(name) == "arg") {
      const auto group = in.ast.get<ast::Paren>(address.operand.id);
      const auto ref = in.ast.get<ast::LocalRef>(group.operand.id);
      check(group.operand.at == 1 && ref.local == 0 && ref.info.type == type &&
            ref.info.category == ast::ValueCategory::lvalue && in.ast.width(args[0].id) == 4, text);
    } else {
      const auto deref = in.ast.get<ast::Unary>(address.operand.id);
      const bool subscript = std::string_view(name) == "a";
      check(deref.op == ast::UnaryOp::deref && deref.info.type == type &&
            deref.info.category == ast::ValueCategory::lvalue && deref.operand.at == (subscript ? 0u : 1u) &&
            in.ast.width(args[0].id) == (subscript ? 5u : 3u) &&
            (subscript ? in.ast.get<ast::Binary>(deref.operand.id).op == ast::BinaryOp::add
                       : in.ast.get<ast::ImplicitConversion>(deref.operand.id).conversion ==
                             ast::ConversionKind::lvalue_to_rvalue), text);
    }
  }
  for (const auto text : {"int g(int *); int f(int n) { return g(&n); }",
                          "int g(char *); int f(void) { char c = 1; return g(&c); }",
                          "int f(void) { const unsigned char b = 2; const unsigned char *q = &(b); return *q; }",
                          "int f(void) { unsigned int u = 3; unsigned int *q = &u; return *q; }"}) {
    const auto input = pp::preprocess(address_session, text, "/c23-unit/address.c");
    check(input.diags.empty() && analyze(input.region, owner), text);
  }
  // N3096 §§6.7.6.2, 6.7.10, 6.3.2.1 and 6.5.6. Complete the array
  // before decaying it at the two argument sites, including its one-past end.
  struct ArrayCase {
    std::string_view declaration;
    unsigned written;
    bool reversed;
  };
  for (const auto& [declaration, written, reversed] : std::array{
           ArrayCase{"int values[] = {11, 22, 33};", 3, false},
           ArrayCase{"int values[3] = {11, 22,};", 2, true},
           ArrayCase{"int values[3] = {};", 0, false}}) {
    const auto text = std::format("int consume(int *, const int *); int f(void) {{ {} return consume(values, {}); }}",
                                  declaration, reversed ? "3 + values" : "values + 3");
    const auto input = pp::preprocess(session, text, "/c23-unit/array.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (!tu || tu->size() != 2 || !tu->back().definition) continue;
    const auto& fn = *tu->back().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    check(slots.size() == 1 && in.types.is<ast::TArray>(slots[0].type), "the object retains its array type");
    if (slots.size() != 1 || !in.types.is<ast::TArray>(slots[0].type)) continue;
    const auto array = in.types.get<ast::TArray>(slots[0].type);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto pointer = ast::pointer_to(in, integer);
    check(array.elem == integer && array.bound != ast::ConstId::none && ast::int_bits(in, array.bound) == ast::Bits128{3, 0},
          "both the inferred and explicit arrays contain three ints");
    const auto object = in.ast.get<ast::LocalVar>(slots[0].decl);
    const auto init = in.ast.get<ast::InitList>(object.init.id);
    const auto elems = in.ast.children(init.elems);
    check(init.info.type == slots[0].type && elems.size() == 3, "normalize every array element");
    if (elems.size() != 3) continue;
    for (unsigned i = 0; i < elems.size(); ++i) {
      const auto site = input.region.locs[fn.begin + 1 + object.init.at + elems[i].at].offset;
      if (i < written) {
        const auto expected = 11 * (i + 1);
        check(in.ast.is<ast::Literal>(elems[i].id) &&
              in.ast.get<ast::Literal>(elems[i].id).value == ast::int_value(in, target, integer, expected) &&
              site == text.find(std::to_string(expected)), "the written element retains its value and location");
      } else {
        check(in.ast.is<ast::ValueInit>(elems[i].id) && in.ast.get<ast::ValueInit>(elems[i].id).info.type == integer &&
              site == text.find('}'), "zero-initialize omitted elements at the closing brace");
      }
    }
    const auto call = in.ast.get<ast::Call>(returned_expression(in, fn));
    const auto args = in.ast.children(call.args);
    check(call.function == tu->front().declaration.entity && args.size() == 2, text);
    if (args.size() != 2) continue;
    const auto decays = [&](ast::NodeId id) {
      if (!in.ast.is<ast::ImplicitConversion>(id)) return false;
      const auto decay = in.ast.get<ast::ImplicitConversion>(id);
      return decay.conversion == ast::ConversionKind::array_to_pointer && decay.info.type == pointer &&
             in.ast.is<ast::LocalRef>(decay.operand.id) && in.ast.get<ast::LocalRef>(decay.operand.id).local == 0;
    };
    check(decays(args[0].id), "pass the initial element pointer without reading the entire array");
    const auto qualify = in.ast.get<ast::ImplicitConversion>(args[1].id);
    check(qualify.conversion == ast::ConversionKind::qualification &&
          qualify.info.type == ast::pointer_to(in, ast::with_cv(integer, ast::Cv::const_)) &&
          in.ast.is<ast::Binary>(qualify.operand.id), "add pointed-to const to the one-past pointer");
    if (!in.ast.is<ast::Binary>(qualify.operand.id)) continue;
    const auto add = in.ast.get<ast::Binary>(qualify.operand.id);
    const auto array_operand = reversed ? add.rhs : add.lhs;
    const auto index_operand = reversed ? add.lhs : add.rhs;
    check(add.op == ast::BinaryOp::add && add.info.type == pointer && decays(array_operand.id) &&
          array_operand.at == (reversed ? 2u : 0u) && index_operand.at == (reversed ? 0u : 2u) &&
          in.ast.width(args[1].id) == 3,
          "both orders of addition use the same array and preserve the three-token span");
  }

  // N3096 §§6.3.1.2–3, 6.5.2.1, 6.5.6, 6.7.10. Each element keeps
  // its own type through initialization, pointer addition and a qualified call.
  {
    using B = ast::Builtin;
    using K = ast::ConversionKind;
    auto c_config = config;
    c_config.standard = lex::SourceStandard::c23;
    pp::Session c_session(host, c_config);
    for (const auto& [spelling, kind] : std::array{
             std::pair{"bool", B::bool_}, std::pair{"_Bool", B::bool_}, std::pair{"signed char", B::signed_char},
             std::pair{"short", B::short_}, std::pair{"unsigned short", B::unsigned_short},
             std::pair{"long", B::long_}, std::pair{"unsigned long", B::unsigned_long},
             std::pair{"long long", B::long_long}, std::pair{"unsigned long long", B::unsigned_long_long}}) {
      const auto text = std::format("int read(const {0} *p) {{ return p[0]; }} "
                                    "int f(void) {{ {0} a[3] = {{0, 2}}; return read(a + 1); }}", spelling);
      const auto input = pp::preprocess(c_session, text, "/c23-unit/integer-array.c");
      const auto tu = analyze(input.region, owner);
      check(input.diags.empty() && tu && tu->size() == 2 && tu->front().definition && tu->back().definition, text);
      if (!tu || tu->size() != 2 || !tu->back().definition) continue;
      const auto& fn = *tu->back().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      const auto type = ast::builtin(in, kind);
      check(slots.size() == 1 && in.types.is<ast::TArray>(slots[0].type) &&
            in.types.get<ast::TArray>(slots[0].type).elem == type, text);
      if (slots.size() != 1) continue;
      const auto init = in.ast.get<ast::LocalVar>(slots[0].decl).init.id;
      const auto elems = in.ast.children(in.ast.get<ast::InitList>(init).elems);
      check(elems.size() == 3 && in.ast.is<ast::ValueInit>(elems[2].id) &&
            in.ast.get<ast::ValueInit>(elems[2].id).info.type == type, text);
      if (elems.size() != 3) continue;
      for (const auto child : elems.first(2)) {
        check(in.ast.is<ast::ImplicitConversion>(child.id), text);
        if (!in.ast.is<ast::ImplicitConversion>(child.id)) continue;
        const auto cast = in.ast.get<ast::ImplicitConversion>(child.id);
        check(cast.info.type == type && cast.conversion == (kind == B::bool_ ? K::boolean : K::integral), text);
      }
      const auto call = in.ast.get<ast::Call>(returned_expression(in, fn));
      const auto args = in.ast.children(call.args);
      check(call.function == tu->front().declaration.entity && args.size() == 1, text);
      if (args.size() != 1) continue;
      const auto qualify = in.ast.get<ast::ImplicitConversion>(args[0].id);
      check(qualify.conversion == K::qualification &&
            qualify.info.type == ast::pointer_to(in, ast::with_cv(type, ast::Cv::const_)) &&
            in.ast.is<ast::Binary>(qualify.operand.id), text);
      if (!in.ast.is<ast::Binary>(qualify.operand.id)) continue;
      const auto add = in.ast.get<ast::Binary>(qualify.operand.id);
      const auto decay = in.ast.get<ast::ImplicitConversion>(add.lhs.id);
      check(add.op == ast::BinaryOp::add && add.info.type == ast::pointer_to(in, type) &&
            decay.info.type == add.info.type && decay.conversion == K::array_to_pointer, text);
    }
  }

  // N3096 §§6.3.1.1, 6.3.2.1, 6.5.2.1, 6.5.15. The conditional reads
  // the selected element before promoting the unsigned byte to int.
  for (const auto cv : {ast::Cv::none, ast::Cv::const_}) {
    const auto text = std::format("int pick(int flag, {}unsigned char *data) {{ return flag ? data[1] : 7; }}",
                                  cv == ast::Cv::none ? "" : "const ");
    const auto input = pp::preprocess(session, text, "/c23-unit/byte.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (!tu || tu->size() != 1 || !tu->front().definition) continue;
    const auto& fn = *tu->front().definition;
    const auto root = returned_expression(in, fn);
    check(in.ast.is<ast::Conditional>(root), "selection retains both arms in a shared conditional");
    if (!in.ast.is<ast::Conditional>(root)) continue;
    const auto choice = in.ast.get<ast::Conditional>(root);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto byte = ast::builtin(in, ast::Builtin::unsigned_char);
    const auto element = ast::with_cv(byte, cv);
    const auto expr = fn.begin + 2;  // skip opening brace and return
    check(choice.info.type == integer && choice.info.category == ast::ValueCategory::prvalue &&
          input.region.locs[expr + choice.then_.at].offset == text.find("data[") &&
          input.region.locs[expr + choice.else_.at].offset == text.find('7') &&
          in.ast.width(choice.then_.id) == 4, "the promoted subscript spans only the selected operand");
    const auto promoted = in.ast.get<ast::ImplicitConversion>(choice.then_.id);
    const auto read = in.ast.get<ast::ImplicitConversion>(promoted.operand.id);
    const auto designated = in.ast.get<ast::Unary>(read.operand.id);
    const auto add = in.ast.get<ast::Binary>(designated.operand.id);
    check(promoted.info.type == integer && promoted.conversion == ast::ConversionKind::integral &&
          read.info.type == byte && read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
          designated.op == ast::UnaryOp::deref && designated.info.type == element &&
          designated.info.category == ast::ValueCategory::lvalue && add.op == ast::BinaryOp::add &&
          add.info.type == ast::pointer_to(in, element) && add.lhs.at == 0 && add.rhs.at == 2 &&
          input.region.locs[expr + choice.then_.at + add.rhs.at].offset == text.find('1'),
          "the address and lvalue retain pointee qualifiers until the unqualified byte read");
  }

  // N3096 §§6.2.5, 6.3.1.1–3, 6.3.2.1, 6.5.16.1 and 6.7.10.
  // Const qualifies the slot. Initialization, reads and assignment
  // results keep the distinct unqualified type before int promotion.
  {
    auto c_config = config;
    c_config.standard = lex::SourceStandard::c23;
    pp::Session c_session(host, c_config);
    using B = ast::Builtin;
    using K = ast::ConversionKind;
    for (const auto& [spelling, kind] : std::array{
             std::pair{"bool", B::bool_}, std::pair{"_Bool", B::bool_}, std::pair{"char", B::char_},
             std::pair{"signed char", B::signed_char}, std::pair{"unsigned char", B::unsigned_char},
             std::pair{"short", B::short_}, std::pair{"unsigned short int", B::unsigned_short}}) {
      const auto text = std::format("int f(unsigned long n) {{ const {0} a = 4294967296UL; "
                                    "{0} b = a; return (b = n) + 1; }}", spelling);
      const auto input = pp::preprocess(c_session, text, "/c23-unit/narrow.c");
      const auto tu = analyze(input.region, owner);
      check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
      if (!tu || tu->size() != 1 || !tu->front().definition) continue;
      const auto& fn = *tu->front().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      const auto type = ast::builtin(in, kind);
      const auto qualified = ast::with_cv(type, ast::Cv::const_);
      const auto integer = ast::builtin(in, B::int_);
      const auto wide = ast::builtin(in, B::unsigned_long);
      const auto conversion = kind == B::bool_ ? K::boolean : K::integral;
      check(slots.size() == 3 && slots[1].type == qualified && slots[2].type == type, text);
      if (slots.size() != 3) continue;
      const auto init = [&](unsigned i) {
        return in.ast.get<ast::ImplicitConversion>(in.ast.get<ast::LocalVar>(slots[i].decl).init.id);
      };
      const auto first = init(1);
      const auto copy = init(2);
      check(first.conversion == conversion && first.info.type == type &&
            in.ast.get<ast::Literal>(first.operand.id).info.type == wide &&
            copy.conversion == K::lvalue_to_rvalue && copy.info.type == type &&
            in.ast.get<ast::LocalRef>(copy.operand.id).info.type == qualified, text);
      const auto sum = in.ast.get<ast::Binary>(returned_expression(in, fn));
      const auto promotion = in.ast.get<ast::ImplicitConversion>(sum.lhs.id);
      const auto group = in.ast.get<ast::Paren>(promotion.operand.id);
      const auto store = in.ast.get<ast::ScalarAssign>(group.operand.id);
      const auto rhs = in.ast.get<ast::ImplicitConversion>(store.rhs.id);
      check(sum.op == ast::BinaryOp::add && sum.info.type == integer &&
            promotion.conversion == K::integral && promotion.info.type == integer &&
            group.info.type == type && store.info.type == type && store.info.category == ast::ValueCategory::prvalue &&
            rhs.conversion == conversion && rhs.info.type == type &&
            in.ast.get<ast::ImplicitConversion>(rhs.operand.id).info.type == wide, text);
    }
    constexpr std::string_view text = "int f(void) { _Bool a=true, b=false; return a + b; }";
    const auto input = pp::preprocess(c_session, text, "/c23-unit/bool.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (tu && tu->size() == 1 && tu->front().definition) {
      const auto slots = in.seqs.elements(tu->front().definition->body.locals);
      check(slots.size() == 2, "both Boolean declarators retain a slot");
      if (slots.size() == 2) {
        for (unsigned i = 0; i < 2; ++i) {
          const auto value = in.ast.get<ast::LocalVar>(slots[i].decl).init.id;
          check(in.ast.is<ast::Literal>(value) && in.ast.get<ast::Literal>(value).info.type == ast::builtin(in, B::bool_) &&
                in.ast.get<ast::Literal>(value).value == ast::bool_value(in, i == 0),
                "C true and false directly initialize Boolean objects");
        }
      }
    }
  }

  // N3096 §§6.3.1.1, 6.3.1.3, 6.7.10 (#4096). Narrow the initializer
  // into a byte slot, then promote the byte before signed subtraction.
  {
    constexpr std::string_view text = "int f(void) { unsigned char b = 511; return b - 256; }";
    const auto input = pp::preprocess(session, text, "/c23-unit/byte-local.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (tu && tu->size() == 1 && tu->front().definition) {
      const auto& fn = *tu->front().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      const auto byte = ast::builtin(in, ast::Builtin::unsigned_char);
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      check(slots.size() == 1 && slots.front().type == byte, "preserve the automatic byte type");
      if (slots.size() == 1) {
        const auto local = in.ast.get<ast::LocalVar>(slots.front().decl);
        const auto init = in.ast.get<ast::ImplicitConversion>(local.init.id);
        check(init.conversion == ast::ConversionKind::integral && init.info.type == byte &&
              in.ast.get<ast::Literal>(init.operand.id).info.type == integer,
              "convert the int initializer before storing it");
      }
      const auto diff = in.ast.get<ast::Binary>(returned_expression(in, fn));
      const auto promotion = in.ast.get<ast::ImplicitConversion>(diff.lhs.id);
      const auto read = in.ast.get<ast::ImplicitConversion>(promotion.operand.id);
      check(diff.op == ast::BinaryOp::sub && diff.info.type == integer &&
            promotion.conversion == ast::ConversionKind::integral && promotion.info.type == integer &&
            read.conversion == ast::ConversionKind::lvalue_to_rvalue && read.info.type == byte &&
            in.ast.get<ast::LocalRef>(read.operand.id).local == 0,
            "read the byte at its own width before promoting to int");
    }
  }

  // N3096 §§6.3.2.1, 6.5.3.4, 6.7.6.3, 6.9. Keep array bounds
  // through parentheses, but an adjusted parameter is already a pointer.
  // An unevaluated direct call must not require an internal definition.
  {
    struct SizeCase {
      std::string_view text;
      ast::u32 bytes;
      ast::u32 width;
    };
    const auto type = ast::builtin(in, target.size_type);
    for (const auto& [text, bytes, width] : std::array{
             SizeCase{"typedef short T; unsigned long f(int *T) { return sizeof(T); }", 8, 4},
             SizeCase{"typedef const int T; unsigned long f(void) { return sizeof(T); }", 4, 4},
             SizeCase{"typedef short T; unsigned long f(void) { return sizeof(const T); }", 2, 5},
             SizeCase{"typedef short T; unsigned long f(void) { return sizeof(T volatile); }", 2, 5},
             SizeCase{"typedef short T; unsigned long f(void) { return sizeof(T *); }", 8, 5},
             SizeCase{"typedef void T; unsigned long f(void) { return sizeof(T *); }", 8, 5},
             SizeCase{"unsigned long f(void) { return sizeof(int[3]); }", 12, 7},
             SizeCase{"unsigned long f(void) { return sizeof(const int[1+2][4]); }", 48, 13},
             SizeCase{"unsigned long f(void) { return sizeof(int *[2][3]); }", 48, 11},
             SizeCase{"unsigned long f(void) { return sizeof(int (*)[3]); }", 8, 10},
             SizeCase{"unsigned long f(void) { return sizeof(const int (*const)[2][1+2]); }", 8, 17},
             SizeCase{"unsigned long f(void) { return sizeof(int *const[3]); }", 24, 9},
             SizeCase{"typedef int Row[3]; unsigned long f(void) { return sizeof(Row *); }", 8, 5},
             SizeCase{"unsigned long f(void) { typedef int Row[3]; return sizeof(Row *const); }", 8, 6},
             SizeCase{"unsigned long f(void) { return sizeof(char[sizeof(int[3])]); }", 12, 13},
             SizeCase{"typedef int Row[3]; unsigned long f(void) { return sizeof(Row[2]); }", 24, 7},
             SizeCase{"unsigned long f(void) { typedef short T; return sizeof(T[2+1]); }", 6, 9},
             SizeCase{"typedef char *P; unsigned long f(void) { return sizeof(P[3]); }", 24, 7},
             SizeCase{"unsigned long f(short n) { return sizeof(int[sizeof n]); }", 8, 8},
             SizeCase{"typedef short Row[3]; unsigned long f(void) { return sizeof(Row); }", 6, 4},
             SizeCase{"typedef short Row[3]; unsigned long f(void) { return sizeof(const Row); }", 6, 5},
             SizeCase{"typedef short Row[3]; unsigned long f(Row Row) { return sizeof(Row); }", 8, 4},
             SizeCase{"typedef short Row[3]; unsigned long f(char Row) { return sizeof(Row); }", 1, 4},
             SizeCase{"typedef short Row[3]; unsigned long f(void) { { int Row; } return sizeof(Row); }", 6, 4},
             SizeCase{"typedef const int *P; unsigned long f(void) { return sizeof(P); }", 8, 4},
             SizeCase{"unsigned long f(void) { unsigned char b=0; return sizeof(b=511); }", 1, 6},
             SizeCase{"unsigned long f(void) { int a[3] = {1}; return sizeof (1, a); }", 8, 6},
             SizeCase{"unsigned long f(void) { int a[3] = {1}; return sizeof ((a)); }", 12, 6},
             SizeCase{"unsigned long f(void) { int a[3]; return sizeof *(&a); }", 12, 6},
             SizeCase{"unsigned long f(void) { int a[3]; return sizeof *(&((a))); }", 12, 10},
             SizeCase{"unsigned long f(int a[]) { return sizeof a; }", 8, 2},
             SizeCase{"unsigned long f(int a[2][3]) { return sizeof a; }", 8, 2},
             SizeCase{"unsigned long f(int a[][3]) { return sizeof a[0]; }", 12, 5},
             SizeCase{"unsigned long f(short a[][3][4]) { return sizeof *a; }", 24, 3},
             SizeCase{"unsigned long f(const int *p) { return sizeof *p; }", 4, 3},
             SizeCase{"unsigned long f(const bool *p) { return sizeof p[1]; }", 1, 5},
             SizeCase{"unsigned long f(const short *p) { return sizeof p[1]; }", 2, 5},
             SizeCase{"unsigned long f(const long long *p) { return sizeof p[1]; }", 8, 5},
             SizeCase{"unsigned long f(void) { int a[3] = {1}; return sizeof a[9]; }", 4, 5},
             SizeCase{"static long read(int); unsigned long f(void) { return sizeof read(3); }", 8, 5}}) {
      const auto input = pp::preprocess(session, text, "/c23-unit/sizeof.c");
      const auto tu = analyze(input.region, owner);
      check(input.diags.empty() && tu && !tu->empty() && tu->back().definition, text);
      if (!tu || tu->empty() || !tu->back().definition) continue;
      const auto id = returned_expression(in, *tu->back().definition);
      check(in.ast.is<ast::Literal>(id) && in.ast.get<ast::Literal>(id).info.type == type &&
            in.ast.get<ast::Literal>(id).value == ast::int_value(in, target, type, bytes) &&
            in.ast.width(id) == width, text);
    }
  }

  const auto self = pp::preprocess(session, "int self(void) { return self(); }\n", "/c23-unit/self.c");
  const auto self_tu = analyze(self.region, ast::seed("/c23-unit/self.c"));
  check(self_tu && self_tu->size() == 1 && self_tu->front().definition,
        "the current function name is visible in its own body");
  if (self_tu && self_tu->size() == 1 && self_tu->front().definition) {
    const auto& function = self_tu->front();
    const auto call = in.ast.get<ast::Call>(returned_expression(in, *function.definition));
    check(call.function == function.declaration.entity, "a recursive return refers to the definition's own identity");
  }

  constexpr std::string_view pick_source =
      "int pick(int first, int selected) { return selected; }\n"
      "int main(void) { return pick(7, 41); }\n";
  const auto pick = pp::preprocess(session, pick_source, "/c23-unit/pick.c");
  const auto pick_tu = analyze(pick.region, ast::seed("/c23-unit/pick.c"));
  check(pick.diags.empty() && pick_tu && pick_tu->size() == 2 && pick_tu->front().definition &&
        pick_tu->back().definition, "a named-int definition and its direct caller share one translation unit");
  if (pick_tu && pick_tu->size() == 2 && pick_tu->front().definition && pick_tu->back().definition) {
    const auto& function = pick_tu->front();
    const auto& definition = *function.definition;
    const auto locals = in.seqs.elements(definition.body.locals);
    const auto parameters = in.seqs.elements(function.declaration.params);
    check(locals.size() == 2 && parameters.size() == 2, "both parameter objects are the first body locals");
    if (locals.size() == 2 && parameters.size() == 2) {
      check(locals[0].name == parameters[0].name && locals[1].name == parameters[1].name &&
            in.names.spelling(locals[0].name) == "first" && in.names.spelling(locals[1].name) == "selected" &&
            locals[0].type == parameters[0].type && locals[1].type == parameters[1].type,
            "the shared locals preserve written parameter order, names and types");
      check(locals[0].flags == sema::local_flag::parameter && locals[1].flags == sema::local_flag::parameter,
            "both locals carry the shared parameter flag");
    }
    const auto value = returned_expression(in, definition);
    check(in.ast.is<ast::ImplicitConversion>(value), "a parameter read retains the shared conversion");
    if (in.ast.is<ast::ImplicitConversion>(value)) {
      const auto conversion = in.ast.get<ast::ImplicitConversion>(value);
      check(conversion.conversion == ast::ConversionKind::lvalue_to_rvalue &&
            conversion.info.category == ast::ValueCategory::prvalue && conversion.operand.at == 0 &&
            in.ast.is<ast::LocalRef>(conversion.operand.id), "convert the parameter lvalue to its int value");
      if (in.ast.is<ast::LocalRef>(conversion.operand.id)) {
        const auto ref = in.ast.get<ast::LocalRef>(conversion.operand.id);
        check(ref.local == 1 && ref.info.category == ast::ValueCategory::lvalue &&
              ref.info.type == conversion.info.type && in.ast.width(conversion.operand.id) == 1,
              "the selected identifier is the second parameter, with the written token width");
      }
      check(pick.region.locs[definition.begin + 2].offset == pick_source.find("selected;"),
            "the return operand retains the identifier's source byte");
    }
    const auto call = in.ast.get<ast::Call>(returned_expression(in, *pick_tu->back().definition));
    check(call.function == function.declaration.entity, "the caller resolves to the definition's identity");
  }
  const auto constant = pp::preprocess(session, "int f(int unused) { return 42; }\n", "/c23-unit/constant.c");
  const auto constant_tu = analyze(constant.region, ast::seed("/c23-unit/constant.c"));
  check(constant_tu && constant_tu->size() == 1 && constant_tu->front().definition &&
        in.seqs.size(constant_tu->front().definition->body.locals) == 1 &&
        in.ast.is<ast::Literal>(returned_expression(in, *constant_tu->front().definition)),
        "constant returns preserve unused named parameters in the frame");

  const auto operands = pp::preprocess(session,
      "int x(void); int answer(int x) { int y = x; return y + x; }", "/c23-unit/operands.c");
  const auto operand_tu = analyze(operands.region, owner);
  check(operands.diags.empty() && operand_tu && operand_tu->size() == 2 && operand_tu->back().definition,
        "a parameter and an initialized local are both arithmetic operands");
  if (operand_tu && operand_tu->size() == 2 && operand_tu->back().definition) {
    const auto value = returned_expression(in, *operand_tu->back().definition);
    check(in.ast.is<ast::Binary>(value), "the result is a shared binary expression");
    if (in.ast.is<ast::Binary>(value)) {
      const auto add = in.ast.get<ast::Binary>(value);
      const auto lhs = in.ast.get<ast::ImplicitConversion>(add.lhs.id);
      const auto rhs = in.ast.get<ast::ImplicitConversion>(add.rhs.id);
      check(add.op == ast::BinaryOp::add &&
            lhs.conversion == ast::ConversionKind::lvalue_to_rvalue &&
            rhs.conversion == ast::ConversionKind::lvalue_to_rvalue &&
            in.ast.get<ast::LocalRef>(lhs.operand.id).local == 1 &&
            in.ast.get<ast::LocalRef>(rhs.operand.id).local == 0,
            "read both frame slots even when the parameter shadows a declared function");
    }
  }

  const auto conditional = pp::preprocess(session,
      "int yes(int); int no(int); int choose(int x) { if (x < 0) return yes(x); return no(8); }",
      "/c23-unit/conditional.c");
  const auto conditional_tu = analyze(conditional.region, owner);
  check(conditional.diags.empty() && conditional_tu && conditional_tu->size() == 3 &&
        conditional_tu->back().definition, "the selected and fallthrough returns can use existing direct calls");
  if (conditional_tu && conditional_tu->size() == 3 && conditional_tu->back().definition) {
    const auto& definition = *conditional_tu->back().definition;
    const auto block = in.ast.get<ast::Compound>(definition.body.tree);
    const auto condition = in.ast.get<ast::If>(in.ast.children(block.stmts).front().id);
    const auto truth = in.ast.get<ast::ImplicitConversion>(condition.condition.id);
    const auto comparison = in.ast.get<ast::ImplicitConversion>(truth.operand.id);
    check(truth.conversion == ast::ConversionKind::boolean &&
          comparison.conversion == ast::ConversionKind::integral &&
          comparison.info.type == ast::builtin(in, ast::Builtin::int_) && in.ast.is<ast::Binary>(comparison.operand.id),
          "a conditional uses the already normalized int comparison result");
    const auto selected = in.ast.get<ast::Call>(in.ast.get<ast::Return>(condition.then_.id).value.id);
    const auto fallthrough = in.ast.get<ast::Call>(returned_expression(in, definition));
    check(selected.function == (*conditional_tu)[0].declaration.entity &&
          fallthrough.function == (*conditional_tu)[1].declaration.entity,
          "each return references the declaration on its own source path");
    const auto selected_args = in.ast.children(selected.args);
    check(selected_args.size() == 1, "the selected return passes one argument");
    if (selected_args.size() == 1) {
      const auto value = in.ast.get<ast::ImplicitConversion>(selected_args[0].id);
      check(value.conversion == ast::ConversionKind::lvalue_to_rvalue &&
            in.ast.get<ast::LocalRef>(value.operand.id).local == 0,
            "forward the current parameter value through the direct call");
    }
  }

  // N3096 §§6.7.6.2, 6.7.6.3. Adjust the parameter before checking
  // compatibility or allocating its slot, retaining the element qualifiers.
  {
    constexpr std::string_view text = "int q(int *a[2]);";
    const auto input = pp::preprocess(session, text, "/c23-unit/array-prototype.c");
    const auto tu = analyze(input.region, owner);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto pointer = ast::pointer_to(in, ast::pointer_to(in, integer));
    const auto signature = ast::function_type(in, integer, std::array{pointer}, {.linkage = ast::LangLinkage::c});
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().declaration.type == signature,
          "a fixed array of pointers adjusts to a pointer to pointer");
    const auto prototype = c23::parse_direct_prototype(in, integer, ast::Compatibility::spec,
                                                      std::span(input.region.tokens).subspan(2), 2);
    check(prototype && prototype->parameters.size() == 1 && prototype->next_token == 10, text);
    if (prototype && prototype->parameters.size() == 1) {
      const auto& param = prototype->parameters.front();
      check(param.begin == 3 && param.name == 5 && param.array && param.array->open == 6 &&
            !param.array->bound_parameter && param.end == 9 && param.object_type == pointer,
            "retain the entire declarator without treating the literal as a parameter reference");
    }
  }
  {
    constexpr std::string_view text = "#define MINIMUM (1 + 1)\nint q(int [const static MINIMUM]);\n";
    const auto input = pp::preprocess(session, text, "/c23-unit/minimum-macro.c");
    const auto tu = analyze(input.region, owner);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto pointer = ast::pointer_to(in, integer);
    const auto prototype = c23::parse_direct_prototype(in, integer, ast::Compatibility::spec,
                                                      std::span(input.region.tokens).subspan(2), 2);
    check(input.diags.empty() && tu && tu->size() == 1 && prototype && prototype->parameters.size() == 1 &&
          prototype->function_type == tu->front().declaration.type && prototype->next_token == 14, text);
    if (prototype && prototype->parameters.size() == 1) {
      const auto& param = prototype->parameters.front();
      check(!param.name && param.object_type == ast::with_cv(pointer, ast::Cv::const_) &&
            param.begin == 3 && param.end == 13 && param.array && param.array->open == 4 &&
            param.array->static_token == 6 && param.array->bound_token == 7 && param.array->close == 12 &&
            input.region.site(6).offset == text.find("static") && input.region.locs[7].expansion != 0,
            "retain the written minimum keyword and the expanded bound of an unnamed parameter");
    }
  }
  for (const auto& [cv, bound] : std::array{
           std::pair{ast::Cv::none, ""}, std::pair{ast::Cv::const_, ""},
           std::pair{ast::Cv::none, "2"}, std::pair{ast::Cv::const_, "2"},
           std::pair{ast::Cv::none, "const"}, std::pair{ast::Cv::const_, "const"},
           std::pair{ast::Cv::none, "const 2"}, std::pair{ast::Cv::const_, "const const 2"},
           std::pair{ast::Cv::none, "2 + 1"}, std::pair{ast::Cv::const_, "const (2 + 1)"},
           std::pair{ast::Cv::none, "static 2"}, std::pair{ast::Cv::const_, "static 1 + 1"},
           std::pair{ast::Cv::none, "const static 2"}, std::pair{ast::Cv::const_, "static const (2 + 1)"},
           std::pair{ast::Cv::none, "1 ? 3 : 1 / 0"}}) {
    const auto text = std::format(
        "int first({0}int [{1}]); int first({0}int *); int first({0}int values[{1}]) {{ return *values; }}",
        cv == ast::Cv::none ? "" : "const ", bound);
    const auto input = pp::preprocess(session, text, "/c23-unit/array-definition.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 3 && tu->back().definition, text);
    if (!tu || tu->size() != 3 || !tu->back().definition) continue;
    const auto& definition = *tu->back().definition;
    const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_, cv));
    const auto object = std::string_view(bound).contains("const") ? ast::with_cv(pointer, ast::Cv::const_) : pointer;
    const auto signature = ast::function_type(in, ast::builtin(in, ast::Builtin::int_), std::array{pointer},
                                               {.linkage = ast::LangLinkage::c});
    const auto slots = in.seqs.elements(definition.body.locals);
    check(slots.size() == 1 && slots[0].type == object && in.names.spelling(slots[0].name) == "values" &&
          slots[0].flags == sema::local_flag::parameter, "the adjusted parameter occupies the pointer slot");
    for (std::size_t i = 0; i < tu->size(); ++i) {
      const auto& entry = (*tu)[i];
      const auto parameters = in.seqs.elements(entry.declaration.params);
      check(entry.group.identity == tu->front().group.identity &&
            entry.declaration.type == signature && parameters.size() == 1 &&
            parameters[0].type == (i == 1 ? pointer : object), text);
    }
    const auto read = in.ast.get<ast::ImplicitConversion>(returned_expression(in, definition));
    const auto deref = in.ast.get<ast::Unary>(read.operand.id);
    const auto address = in.ast.get<ast::ImplicitConversion>(deref.operand.id);
    check(deref.op == ast::UnaryOp::deref && deref.info.type == ast::builtin(in, ast::Builtin::int_, cv) &&
          address.conversion == ast::ConversionKind::lvalue_to_rvalue && address.info.type == pointer &&
          in.ast.get<ast::LocalRef>(address.operand.id).local == 0 &&
          in.ast.get<ast::LocalRef>(address.operand.id).info.type == object,
          "indirection reads an adjusted pointer parameter without a second array decay");
  }

  // N3096 §§6.2.1 and 6.6. T names the preceding parameter here.
  // Resolving sizeof(T) as the outer char alias would make the bound zero.
  {
    constexpr std::string_view text =
        "typedef char T; int f(int T, int a[sizeof(T) - 1]); "
        "int f(int T, int a[sizeof(T) - 1]) { return a[2]; }";
    const auto input = pp::preprocess(session, text, "/c23-unit/bound-shadow.c");
    const auto tu = analyze(input.region, owner);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto signature = ast::function_type(in, integer, std::array{integer, ast::pointer_to(in, integer)},
                                               {.linkage = ast::LangLinkage::c});
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition &&
          tu->front().declaration.type == signature && tu->back().declaration.type == signature &&
          tu->front().declaration.entity == tu->back().declaration.entity, text);
  }

  // Bracket const leaves the elements writable. Element const leaves
  // the adjusted pointer writable.
  for (const auto text : {"int f(int a[const 2]) { return ++a[0]; }",
                          "int f(int a[static const 2]) { return ++a[0]; }",
                          "int f(const int a[static 2]) { ++a; return *a; }",
                          "int f(const int a[2]) { ++a; return *a; }"}) {
    const auto input = pp::preprocess(session, text, "/c23-unit/parameter-qualification.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
  }

  // N3096 §§6.7.3 and 6.7.6.3. Qualification of an array typedef
  // belongs to the element. Adjustment discards the extent alone.
  for (const auto cv : {ast::Cv::none, ast::Cv::const_}) {
    const auto text = std::format(
        "typedef int Row[3]; typedef {0}int Other[5]; "
        "int read({0}Row); int read(Other); int read({0}int *); "
        "int read({0}Row values) {{ values++; return values[0]; }}",
        cv == ast::Cv::none ? "" : "const ");
    const auto input = pp::preprocess(session, text, "/c23-unit/array-alias-param.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 4 && tu->back().definition, text);
    if (!tu || tu->size() != 4 || !tu->back().definition) continue;
    const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_, cv));
    for (const auto& fn : *tu) {
      const auto params = in.seqs.elements(fn.declaration.params);
      check(fn.group.identity == tu->front().group.identity &&
            fn.declaration.type == tu->front().declaration.type &&
            params.size() == 1 && in.canonical(params[0].type) == pointer, text);
    }
    const auto slots = in.seqs.elements(tu->back().definition->body.locals);
    check(slots.size() == 1 && slots[0].type == pointer && in.names.spelling(slots[0].name) == "values" &&
          slots[0].flags == sema::local_flag::parameter, "array alias adjusts to a modifiable pointer object");
  }

  // N3096 §§6.3.1.3, 6.5.2.2 and 6.8.6.4. Read each parameter in its own
  // type, convert at the prototype boundary and convert again at the return.
  struct IntegerCase {
    std::string_view spelling;
    ast::Builtin type;
  };
  constexpr std::array integer_cases{
      IntegerCase{"int", ast::Builtin::int_},
      IntegerCase{"unsigned int", ast::Builtin::unsigned_int},
      IntegerCase{"long", ast::Builtin::long_},
      IntegerCase{"unsigned long", ast::Builtin::unsigned_long},
      IntegerCase{"long long", ast::Builtin::long_long},
      IntegerCase{"unsigned long long", ast::Builtin::unsigned_long_long}};
  for (const auto& [spelling, type] : integer_cases) {
    const auto text = std::format("{0} id({0}); {0} id({0} n) {{ return n; }} int use(void) {{ return id(4); }}", spelling);
    const auto input = pp::preprocess(session, text, "/c23-unit/typed.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 3 && (*tu)[1].definition && tu->back().definition, text);
    if (!tu || tu->size() != 3 || !(*tu)[1].definition || !tu->back().definition) continue;
    const auto expected = ast::builtin(in, type);
    const auto& identity = *(*tu)[1].definition;
    const auto slots = in.seqs.elements(identity.body.locals);
    const auto read = in.ast.get<ast::ImplicitConversion>(returned_expression(in, identity));
    check(slots.size() == 1 && slots.front().type == expected && read.info.type == expected &&
          read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
          in.ast.get<ast::LocalRef>(read.operand.id).info.type == expected, text);
    auto value = returned_expression(in, *tu->back().definition);
    if (type != ast::Builtin::int_) {
      const auto to_int = in.ast.get<ast::ImplicitConversion>(value);
      check(to_int.conversion == ast::ConversionKind::integral &&
            to_int.info.type == ast::builtin(in, ast::Builtin::int_), "convert the call result for the caller");
      value = to_int.operand.id;
    }
    const auto call = in.ast.get<ast::Call>(value);
    const auto args = in.ast.children(call.args);
    check(call.function == tu->front().declaration.entity && call.function == (*tu)[1].declaration.entity &&
          call.info.type == expected && args.size() == 1, text);
    if (args.size() != 1) continue;
    if (type == ast::Builtin::int_) {
      check(in.ast.is<ast::Literal>(args.front().id), "the int argument needs no conversion");
    } else {
      const auto argument = in.ast.get<ast::ImplicitConversion>(args.front().id);
      check(argument.info.type == expected && argument.conversion == ast::ConversionKind::integral &&
            in.ast.is<ast::Literal>(argument.operand.id), "convert the argument to the prototype parameter type");
    }
  }
  {
    // N3096 §§6.2.1, 6.5.2.2. The recursive references bind before the definition ends.
    constexpr std::string_view text =
        "unsigned long fib(unsigned long n) { if (n == 0) return 0; if (n == 1) return 1;"
        " return fib(n - 1) + fib(n - 2); }";
    const auto input = pp::preprocess(session, text, "/c23-unit/fib.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (tu && tu->size() == 1 && tu->front().definition) {
      const auto& function = tu->front();
      const auto sum = in.ast.get<ast::Binary>(returned_expression(in, *function.definition));
      const auto type = ast::builtin(in, ast::Builtin::unsigned_long);
      check(sum.op == ast::BinaryOp::add && sum.info.type == type, "add in the recursive result type");
      for (const auto child : {sum.lhs, sum.rhs}) {
        const auto call = in.ast.get<ast::Call>(child.id);
        const auto args = in.ast.children(call.args);
        check(call.function == function.declaration.entity && call.info.type == type && args.size() == 1 &&
              in.ast.is<ast::Binary>(args.front().id) && in.ast.get<ast::Binary>(args.front().id).info.type == type,
              "each recursive argument retains its own arithmetic subtree");
      }
    }
  }
  {
    // N3096 §§6.5, 6.5.2.2. The nested call occurs in just the second
    // argument. Its own literal arguments permit the shared leaf form.
    constexpr std::string_view text =
        "int combine(int, int); int leaf(int, int); int run(void) { return combine(1, leaf(2, 3)); }";
    const auto input = pp::preprocess(session, text, "/c23-unit/sequencing.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 3 && tu->back().definition, text);
    if (tu && tu->size() == 3 && tu->back().definition) {
      const auto result = returned_expression(in, *tu->back().definition);
      check(in.ast.is<ast::UnsequencedCall>(result), "the enclosing C call preserves unsequenced arguments");
      if (in.ast.is<ast::UnsequencedCall>(result)) {
        const auto outer = in.ast.get<ast::UnsequencedCall>(result);
        const auto args = in.ast.children(outer.args);
        check(outer.function == tu->front().declaration.entity &&
              outer.info.type == ast::builtin(in, ast::Builtin::int_) &&
              args.size() == 2 && in.ast.is<ast::Literal>(args[0].id) && in.ast.is<ast::Call>(args[1].id),
              "preserve the outer signature and source argument order");
        if (args.size() == 2 && in.ast.is<ast::Call>(args[1].id)) {
          const auto inner = in.ast.get<ast::Call>(args[1].id);
          check(inner.function == (*tu)[1].declaration.entity && in.ast.children(inner.args).size() == 2,
                "the two-argument leaf retains the shared call representation");
        }
      }
    }
  }
  for (const auto text : {
           "int f(int,int); int g(void); int m(void) { return f(4,g()); }",
           "int f(long); int m(void) { return f(4); }",
           "int f(int); int m(void) { return f(4u); }",
           "int g(void); int f(int x) { return x + g(); }",
           "int g(int); int f(int x) { return g(x + 1); }",
           "int g(void); int f(void) { if (g()) return 7; return 11; }",
           "int get(const int *); int id(int); int f(void) { int n = 2; return id(get(&n) + 1); }"}) {
    const auto input = pp::preprocess(session, text, "/c23-unit/nested.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && !tu->empty() && tu->back().definition, text);
  }

  // N3096 §§6.8.5.1 and 6.5.16.1. No implicit narrowing to int may
  // intervene between the high-bit-only operand and the truth conversion.
  {
    constexpr std::string_view text =
        "unsigned long clear(unsigned long n) { while (n & 4294967296UL) n = 0; return n; }";
    const auto input = pp::preprocess(session, text, "/c23-unit/wide-loop.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (tu && tu->size() == 1 && tu->front().definition) {
      const auto& fn = *tu->front().definition;
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      check(stmts.size() == 2 && in.ast.is<ast::While>(stmts[0].id) && in.ast.is<ast::Return>(stmts[1].id),
            "the unbraced loop ends before the return");
      if (stmts.size() == 2 && in.ast.is<ast::While>(stmts[0].id)) {
        const auto loop = in.ast.get<ast::While>(stmts[0].id);
        const auto truth = in.ast.get<ast::ImplicitConversion>(loop.condition.id);
        const auto mask = in.ast.get<ast::Binary>(truth.operand.id);
        const auto wide = ast::builtin(in, ast::Builtin::unsigned_long);
        check(truth.conversion == ast::ConversionKind::boolean && mask.op == ast::BinaryOp::bit_and && mask.info.type == wide &&
              in.ast.get<ast::Literal>(mask.rhs.id).value == ast::int_value(in, target, wide, 4294967296ULL),
              "the mask and the complete condition preserve bit 32");
        const auto expr = in.ast.get<ast::ExprStmt>(loop.body.id);
        const auto discard = in.ast.get<ast::ImplicitConversion>(expr.expr.id);
        const auto store = in.ast.get<ast::ScalarAssign>(discard.operand.id);
        const auto value = in.ast.get<ast::ImplicitConversion>(store.rhs.id);
        check(discard.conversion == ast::ConversionKind::to_void && store.info.type == wide &&
              store.info.category == ast::ValueCategory::prvalue &&
              value.conversion == ast::ConversionKind::integral && value.info.type == wide &&
              in.ast.get<ast::LocalRef>(store.lhs.id).local == 0 &&
              input.region.locs[fn.begin + stmts[0].at + loop.body.at].offset == text.find("n = 0"),
              "convert the assignment to the wide parameter and discard its result");
      }
    }
  }

  for (const auto text : {
           "int f(int n) { if (0, n) return 1; return 2; }",
           "int f(int n) { while (0, n) --n; do ++n; while (n, 0); return n; }",
           "int f(int n) { for (; 1, n; --n) ; return n; }",
           "int f(int n) { switch (1, n) { case 2: return 4; } return 0; }",
           "int f(int n) { int m=0; m = n ? 0, n : 1, n++; return m; }",
           "int pair(int,int); int f(int n) { return pair(n ? 1, n : 2, n); }"}) {
    const auto input = pp::preprocess(session, text, "/c23-unit/comma-controls.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && !tu->empty() && tu->back().definition, text);
  }

  // N3096 §§6.2.1, 6.5.2.2 and 6.7.10. The comma between arguments
  // belongs to the call. The next comma introduces a new declarator.
  for (const auto& [spelling, type] : integer_cases) {
    const auto text = std::format(
        "{0} combine({0}, {0}); {0} f({0} x) {{ {0} first = combine(x, 3), copy = first; "
        "while (copy) {{ {0} before = x, x = combine(before, copy), after = x; copy = 0; }} return x; }}",
        spelling);
    const auto input = pp::preprocess(session, text, "/c23-unit/scope.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (!tu || tu->size() != 2 || !tu->back().definition) continue;
    const auto& fn = *tu->back().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto expected = ast::builtin(in, type);
    check(slots.size() == 6 && std::ranges::all_of(slots, [&](const auto& slot) { return slot.type == expected; }),
          "all declarators retain the common type, including the shadowing local");
    if (slots.size() != 6) continue;
    const auto initializer = [&](ast::u32 slot) { return in.ast.get<ast::LocalVar>(slots[slot].decl).init.id; };
    const auto reads = [&](ast::NodeId id, ast::u32 slot) {
      if (!in.ast.is<ast::ImplicitConversion>(id)) return false;
      const auto read = in.ast.get<ast::ImplicitConversion>(id);
      return read.conversion == ast::ConversionKind::lvalue_to_rvalue && read.info.type == expected &&
             in.ast.is<ast::LocalRef>(read.operand.id) && in.ast.get<ast::LocalRef>(read.operand.id).local == slot;
    };
    check(slots[0].name == slots[4].name && reads(initializer(2), 1) && reads(initializer(3), 0) &&
          reads(initializer(5), 4) && reads(returned_expression(in, fn), 0),
          "before and after the loop-local binding, x denotes the parameter");
    for (const auto index : {1u, 4u}) {
      const auto init = in.ast.get<ast::Call>(initializer(index));
      const auto args = in.ast.children(init.args);
      check(init.function == tu->front().declaration.entity && init.info.type == expected && args.size() == 2 &&
            (index == 1 ? reads(args[0].id, 0) : reads(args[0].id, 3) && reads(args[1].id, 2)),
            "initializer calls read the completed objects in scope at each declaration");
    }
  }
  for (const auto text : {
           "int f(void) { int x = 1 + 2; return x; }",
           "int f(void) { int x = 1; int y = x + 1; return y; }",
           "int f(void) { int x = 1u; return x; }",
           "int f(void) { while (0) { int n=0; } return 0; }",
           "int g(void); int f(void) { while (0) { int g = 1; } while (0) { int g = 2; } return g(); }"}) {
    const auto input = pp::preprocess(session, text, "/c23-unit/local.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && !tu->empty() && tu->back().definition, text);
  }

  // N3096 §§6.5.15–17. Keep grouping, comma and the outer
  // declarator boundary independent of right-associative assignment.
  for (const auto text : {
           "int f(int x) { return (x) = 4; }",
           "int f(int x) { return (x=5) * 2; }",
           "int f(int x) { return x=3, x+1; }",
           "int f(int x) { int y=x=2, z=y; return z; }",
           "int f(int x, int y) { x=y=4; return x+y; }",
           "int f(int x, int y) { return x = y ? 2 : 3; }",
           "int f(int x, int y) { return x ? y=2 : 3; }",
           "int f(int x) { x += sizeof(x=2); return x; }",
           "int f(void) { unsigned char b=1; b=511; return b; }"}) {
    const auto input = pp::preprocess(session, text, "/c23-unit/assignment.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
  }

  // Use distinct objects so the depth test never depends on multiple
  // unsequenced writes to the same object.
  for (const unsigned count : {128u, 129u}) {
    std::string text = "int f(void) { int ";
    for (unsigned i = 0; i < count; ++i) text += std::format("x{}=0{}", i, i + 1 == count ? ";" : ",");
    text += " return ";
    for (unsigned i = 0; i < count; ++i) text += std::format("x{}=", i);
    text += "1; }";
    const auto input = pp::preprocess(session, text, "/c23-unit/assignment-depth.c");
    const auto tu = analyze(input.region, owner);
    if (count == 128) {
      check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition &&
            in.ast.width(returned_expression(in, *tu->front().definition)) == 2 * count + 1,
            "128 assignment operators fit the shared expression depth limit");
    } else {
      const auto* error = tu ? nullptr : std::get_if<c23::IntReturnBodyError>(&tu.error().failure);
      check(input.diags.empty() && error && has_return_problem(*error, c23::IntExpressionProblem::nested_too_deeply) &&
            input.region.site(tu.error().at.offset).offset == text.find('=', text.find("return")),
            "the excess outer assignment is diagnosed at its equals sign");
    }
  }

  // Exercise N3096 §6.5.2.2 calls at the §5.2.4.1 parenthesis nesting scale.
  // YCXX counts each call in the same 128-level expression depth budget.
  struct Nesting {
    unsigned calls;
    unsigned parentheses;
    bool accepted;
  };
  for (const auto& [calls, parentheses, accepted] : std::array{
           Nesting{63, 0, true}, Nesting{128, 0, true}, Nesting{129, 0, false}, Nesting{4096, 0, false},
           Nesting{64, 64, true}, Nesting{64, 65, false}}) {
    std::string text = "int id(int); int run(void) { return ";
    const auto outermost = text.size();
    for (unsigned i = 0; i < calls; ++i) text += "id(";
    text.append(parentheses, '(');
    text += '1';
    text.append(calls + parentheses, ')');
    text += "; }";
    const auto input = pp::preprocess(session, text, "/c23-unit/call-depth.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty(), "preprocess nested one-argument calls");
    if (accepted) {
      check(tu && tu->size() == 2 && tu->back().definition &&
            in.ast.width(returned_expression(in, *tu->back().definition)) == 3 * calls + 2 * parentheses + 1,
            std::format("retain the whole expression with {} calls and {} parentheses", calls, parentheses));
    } else {
      const auto* error = tu ? nullptr : std::get_if<c23::IntReturnBodyError>(&tu.error().failure);
      check(error && has_return_problem(*error, c23::IntExpressionProblem::nested_too_deeply) &&
            tu.error().at.item == item && tu.error().at.offset < input.region.locs.size() &&
            input.region.locs[tu.error().at.offset].offset == outermost,
            std::format("locate excessive nesting of {} calls and {} parentheses at the outer call", calls, parentheses));
    }
  }

  // N3096 §§6.5/3, 6.5.2.1 and 6.3.2.1. E1[E2] designates the
  // element through unsequenced addition, preserving both source positions.
  for (const bool reversed : {false, true}) {
    const auto text = std::format("int at(const int *p, int i) {{ return {}; }}", reversed ? "i[p]" : "p[i]");
    const auto input = pp::preprocess(session, text, "/c23-unit/element.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (!tu || tu->size() != 1 || !tu->front().definition) continue;
    const auto& fn = *tu->front().definition;
    const auto id = returned_expression(in, fn);
    const auto read = in.ast.get<ast::ImplicitConversion>(id);
    const auto deref = in.ast.get<ast::Unary>(read.operand.id);
    const auto add = in.ast.get<ast::Binary>(deref.operand.id);
    const auto element = ast::builtin(in, ast::Builtin::int_, ast::Cv::const_);
    check(read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
          read.info.type == ast::builtin(in, ast::Builtin::int_) && deref.op == ast::UnaryOp::deref &&
          deref.info.category == ast::ValueCategory::lvalue && deref.info.type == element &&
          add.op == ast::BinaryOp::add && add.info.type == ast::pointer_to(in, element) && in.ast.width(id) == 4,
          "the dereference preserves const until the element is read as int");
    const auto pointer = reversed ? add.rhs : add.lhs;
    const auto index = reversed ? add.lhs : add.rhs;
    const auto pointer_read = in.ast.get<ast::ImplicitConversion>(pointer.id);
    const auto index_read = in.ast.get<ast::ImplicitConversion>(index.id);
    const auto begin = fn.begin + 2 + read.operand.at + deref.operand.at;
    check(in.ast.get<ast::LocalRef>(pointer_read.operand.id).local == 0 &&
          in.ast.get<ast::LocalRef>(index_read.operand.id).local == 1 &&
          input.region.locs[begin + pointer.at].offset == text.rfind('p') &&
          input.region.locs[begin + index.at].offset == text.rfind('i'),
          "the two operands retain their written order and their own slots");
  }
  for (const auto levels : {64u, 65u, 4096u}) {
    std::string text = "int f(int *p) { return ";
    const auto start = text.size();
    for (unsigned i = 0; i < levels; ++i) text += "p[";
    text += '0';
    text.append(levels, ']');
    text += "; }";
    const auto input = pp::preprocess(session, text, "/c23-unit/subscript-depth.c");
    const auto tu = analyze(input.region, owner);
    if (levels == 64) {
      check(tu && tu->size() == 1 && tu->front().definition &&
            in.ast.width(returned_expression(in, *tu->front().definition)) == 3 * levels + 1,
            "64 nested subscripts fit the budget of 128 additions and dereferences");
    } else {
      const auto* error = tu ? nullptr : std::get_if<c23::IntReturnBodyError>(&tu.error().failure);
      check(error && has_return_problem(*error, c23::IntExpressionProblem::nested_too_deeply) &&
            tu.error().at.item == item && tu.error().at.offset < input.region.locs.size() &&
            input.region.locs[tu.error().at.offset].offset == start + (levels == 65 ? 1 : 0),
            "locate the outer bracket on excess tree depth or the root on excessive parser recursion");
    }
  }

  // N3096 §§6.2.1, 6.5.2.1, 6.5.16 and 6.7.10. Shadow the signed
  // array with a wider bound and a different element type, then leave scope.
  {
    constexpr std::string_view text =
        "int f(int i) { int bins[] = {3}; { unsigned int bins[2] = {1}; "
        "i[bins] = -1; bins[i] += 1UL; } 0[bins] = 4; return bins[0]; }";
    const auto input = pp::preprocess(session, text, "/c23-unit/indexed.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (tu && tu->size() == 1 && tu->front().definition) {
      const auto& fn = *tu->front().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      const auto unsigned_type = ast::builtin(in, ast::Builtin::unsigned_int);
      check(slots.size() == 3 && stmts.size() == 4 && slots[1].name == slots[2].name &&
            in.types.get<ast::TArray>(slots[1].type).elem == integer &&
            in.types.get<ast::TArray>(slots[2].type).elem == unsigned_type, "each array keeps its own element type and slot");
      if (slots.size() == 3 && stmts.size() == 4) {
        const auto init = in.ast.get<ast::LocalVar>(slots[2].decl).init;
        const auto elems = in.ast.children(in.ast.get<ast::InitList>(init.id).elems);
        check(elems.size() == 2 && in.ast.get<ast::ImplicitConversion>(elems[0].id).info.type == unsigned_type &&
              in.ast.get<ast::ValueInit>(elems[1].id).info.type == unsigned_type,
              "convert the written initializer and zero-fill the tail in unsigned int");
        const auto update = [&](ast::Child statement, ast::u32 base, std::string_view spelling,
                                ast::u32 slot, bool reversed, ast::AssignOp op, ast::QualType expected) {
          const auto expr = in.ast.get<ast::ExprStmt>(statement.id).expr;
          const auto discard = in.ast.get<ast::ImplicitConversion>(expr.id);
          const auto store = in.ast.get<ast::ScalarAssign>(discard.operand.id);
          check(store.info.type == (slot == 1 ? integer : unsigned_type) &&
                store.info.category == ast::ValueCategory::prvalue &&
                store.op == op && store.computation == expected, spelling);
          const auto element = in.ast.get<ast::Unary>(store.lhs.id);
          const auto add = in.ast.get<ast::Binary>(element.operand.id);
          const auto array = reversed ? add.rhs : add.lhs;
          const auto decay = in.ast.get<ast::ImplicitConversion>(array.id);
          const auto begin = base + statement.at + expr.at + discard.operand.at;
          check(discard.conversion == ast::ConversionKind::to_void && element.op == ast::UnaryOp::deref &&
                element.info.category == ast::ValueCategory::lvalue && element.info.type == (slot == 1 ? integer : unsigned_type) &&
                add.op == ast::BinaryOp::add && decay.conversion == ast::ConversionKind::array_to_pointer &&
                in.ast.get<ast::LocalRef>(decay.operand.id).local == slot &&
                input.region.locs[begin + store.lhs.at].offset == text.find(spelling) &&
                input.region.locs[begin + store.rhs.at].offset == text.find(spelling) + spelling.find("= ") + 2,
                spelling);
        };
        const auto block = in.ast.children(in.ast.get<ast::Compound>(stmts[1].id).stmts);
        check(block.size() == 3, "the inner array declaration precedes both indexed operations");
        if (block.size() == 3) {
          update(block[1], fn.begin + stmts[1].at, "i[bins] = -1", 2, true, ast::AssignOp::assign, unsigned_type);
          update(block[2], fn.begin + stmts[1].at, "bins[i] += 1UL", 2, false, ast::AssignOp::add,
                 ast::builtin(in, ast::Builtin::unsigned_long));
        }
        update(stmts[2], fn.begin, "0[bins] = 4", 1, true, ast::AssignOp::assign, integer);
      }
    }
  }
  auto pointer_config = config;
  pointer_config.standard = lex::SourceStandard::c23;
  pp::Session pointer_session(host, pointer_config);
  for (const auto text : {
           "int f(int *p) { if (p) return 1; return 0; }",
           "int f(const void *p, int *q) { return _Generic(p && q, int: 1) + _Generic(q || p, int: 2); }",
           "int f(int *p) { while (p) break; do { if (!p) break; } while (p); for (; p; ) break; return !!p; }",
           "int f(int *p) { int *q = p; if (q) { int q = 0; return !q; } return q ? 2 : 3; }",
           "int f(void) { static const unsigned int a[2] = {3,4}; while (a) break; return !a; }",
           "int f(int *p) { return p ? *p : 0; }",
           "int f(int *p) { return !(p = 0) || p; }",
           "int read(const unsigned int *p) { return p[0] == 42U; } "
           "int f(void) { unsigned int a[] = {42U}; return read(a); }",
           "void set(unsigned int *const p) { p[0] = 1; }",
           "int f(int *p) { for (; 0; p++) {} return 0; }",
           "int f(const unsigned char *p) { ++p; p--; p++; --p; return p[0]; }",
           "int f(const unsigned int *p, int n) { for (; n; --p) --n; return p[0]; }",
           "int read(const unsigned char *p) { return 0[p]; } "
           "int f(void) { const unsigned char a[] = {0,255}; return read(a + 1); }",
           "int f(void) { const int a[2] = {9}; return a[1]; }",
           "void f(int *p, int *q) { p[0] *= *q; 1[p] ^= 3UL; }",
           "int f(int n, const int *p) { n *= *p++; return n; }",
           "int f(int n) { for (n |= 1; n; n /= 2) n &= 15; return n; }",
           "void use(void *); void f(unsigned int *p) { use(p); }",
           "void use(unsigned int *); void f(void *p) { use(p); }"}) {
    const auto input = pp::preprocess(pointer_session, text, "/c23-unit/unsigned-pointer.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && !tu->empty() && tu->back().definition, text);
  }

  // N3096 §§6.4.5, 6.5.2.1, 6.5.6. Adjacent spellings are one array,
  // including embedded zeros. A subscript can name the final terminator.
  for (const auto text : {
           R"(int f(void) { return "A\0" "B"[3]; })",
           R"(int f(void) { return 2["\x41" "\000" "B"]; })",
           R"(int read(char *p) { return p[0]; } int f(void) { return read("AB" + 1); })",
           R"(int read(const char *p) { return p[0]; } int f(void) { return read(1 + "A" "B"); })"}) {
    const auto input = pp::preprocess(session, text, "/c23-unit/string.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && !tu->empty() && tu->back().definition, text);
  }

  // N3096 §6.7.10. The final null fits an inferred or padded bound,
  // but an exact fit stores only the three explicitly written bytes.
  for (const auto& [declaration, size] : std::array{
           std::pair{R"(char a[] = "A\0" "B";)", 4u}, std::pair{R"(char a[3] = "A\0" "B";)", 3u},
           std::pair{R"(char a[3] = {"A\0" "B",};)", 3u},
           std::pair{R"(char a[6] = {"A\0" "B",};)", 6u}, std::pair{R"(Text a = "A\0" "B";)", 6u}}) {
    const auto text = std::format("typedef char Text[6]; int f(void) {{ {} a[1] = 'x'; return a[1]; }}", declaration);
    const auto input = pp::preprocess(session, text, "/c23-unit/string-array.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (!tu || tu->size() != 1 || !tu->front().definition) continue;
    const auto& fn = *tu->front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto character = ast::builtin(in, ast::Builtin::char_);
    check(slots.size() == 1 && in.types.is<ast::TArray>(slots[0].type), text);
    if (slots.size() != 1 || !in.types.is<ast::TArray>(slots[0].type)) continue;
    const auto array = in.types.get<ast::TArray>(slots[0].type);
    const auto init = in.ast.get<ast::LocalVar>(slots[0].decl).init;
    const auto elements = in.ast.children(in.ast.get<ast::InitList>(init.id).elems);
    check(array.elem == character && ast::int_bits(in, array.bound) == ast::Bits128{size, 0} &&
          elements.size() == size, text);
    constexpr std::array<ast::u64, 4> bytes{'A', 0, 'B', 0};
    for (std::size_t i = 0; i < elements.size(); ++i) {
      const auto id = elements[i].id;
      if (i >= bytes.size()) {
        check(in.ast.is<ast::ValueInit>(id), "zero-fill the remainder after the string terminator");
        continue;
      }
      const auto literal = in.ast.get<ast::Literal>(id);
      check(literal.info.type == character && ast::int_bits(in, literal.value) == ast::Bits128{bytes[i], 0} &&
            in.ast.width(id) == 2 && input.region.site(fn.begin + 1 + init.at + elements[i].at).offset == text.find('"'),
            "each initialized byte retains the complete adjacent string span");
    }
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    const auto expr = in.ast.get<ast::ExprStmt>(stmts[1].id);
    const auto discard = in.ast.get<ast::ImplicitConversion>(expr.expr.id);
    const auto store = in.ast.get<ast::ScalarAssign>(discard.operand.id);
    check(discard.conversion == ast::ConversionKind::to_void && store.info.type == character &&
          store.info.category == ast::ValueCategory::prvalue &&
          in.ast.get<ast::ImplicitConversion>(store.rhs.id).info.type == character,
          "convert the character constant to the mutable array's element type before storing");
  }

  // N3096 §§6.2.5, 6.4.5 and 6.7.10. The same ordinary code units
  // have distinct signed and unsigned values on this eight-bit target.
  {
    using B = ast::Builtin;
    auto c_config = config;
    c_config.standard = lex::SourceStandard::c23;
    pp::Session c_session(host, c_config);
    struct Shape { std::string_view bound; unsigned size; bool braced; };
    for (const auto& [name, kind] : std::array{
             std::pair{"signed char", B::signed_char}, std::pair{"unsigned char", B::unsigned_char}}) {
      const auto type = ast::builtin(in, kind);
      const auto bytes = kind == B::signed_char ? std::array{-128, 0, -1, 0} : std::array{128, 0, 255, 0};
      for (const auto& [bound, size, braced] : std::array{
               Shape{"", 4, false}, Shape{"3", 3, false}, Shape{"6", 6, true}}) {
        const auto text = std::format(
            R"(int read({0}{1} *); int f(void) {{ {0}{1} a[{2}] = {3}"\200\0" "\377"{4}; return read(a); }})",
            braced ? "const " : "", name, bound, braced ? "{" : "", braced ? ",}" : "");
        const auto input = pp::preprocess(c_session, text, "/c23-unit/byte-string.c");
        const auto tu = analyze(input.region, owner);
        check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
        if (!tu || tu->size() != 2 || !tu->back().definition) continue;
        const auto& fn = *tu->back().definition;
        const auto slots = in.seqs.elements(fn.body.locals);
        const auto element = braced ? ast::with_cv(type, ast::Cv::const_) : type;
        const auto array = ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, size));
        check(slots.size() == 1 && slots[0].type == array && in.ast.is<ast::LocalVar>(slots[0].decl), text);
        if (slots.size() != 1 || !in.ast.is<ast::LocalVar>(slots[0].decl)) continue;
        const auto init = in.ast.get<ast::LocalVar>(slots[0].decl).init;
        const auto list = in.ast.get<ast::InitList>(init.id);
        const auto elements = in.ast.children(list.elems);
        check(list.info.type == array && elements.size() == size, text);
        for (std::size_t i = 0; i < elements.size(); ++i) {
          const auto child = elements[i];
          if (i >= bytes.size()) {
            check(in.ast.is<ast::ValueInit>(child.id) && in.ast.get<ast::ValueInit>(child.id).info.type == type, text);
            continue;
          }
          const auto site = input.region.site(fn.begin + 1 + init.at + child.at);
          check(in.ast.is<ast::Literal>(child.id) && in.ast.get<ast::Literal>(child.id).info.type == type &&
                in.ast.get<ast::Literal>(child.id).value == ast::int_value(in, target, type, bytes[i]) &&
                in.ast.width(child.id) == 2 && site.offset == text.find('"'), text);
        }
        const auto args = in.ast.children(in.ast.get<ast::Call>(returned_expression(in, fn)).args);
        check(args.size() == 1 && in.ast.is<ast::ImplicitConversion>(args[0].id) &&
              in.ast.get<ast::ImplicitConversion>(args[0].id).conversion == ast::ConversionKind::array_to_pointer &&
              in.ast.get<ast::ImplicitConversion>(args[0].id).info.type == ast::pointer_to(in, element), text);
      }
    }
  }

  // N3096 §§6.5.3.2, 6.5.6. Read through the current pointer, advance
  // its own slot, and subtract the unchanged starting pointer.
  {
    constexpr std::string_view text =
        "long length(const char *text) { const char *end = text; while (*end) ++end; return end - text; }";
    const auto input = pp::preprocess(session, text, "/c23-unit/pointer-local.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (tu && tu->size() == 1 && tu->front().definition) {
      const auto& fn = *tu->front().definition;
      const auto slots = in.seqs.elements(fn.body.locals);
      const auto element = ast::builtin(in, ast::Builtin::char_, ast::Cv::const_);
      const auto pointer = ast::pointer_to(in, element);
      check(slots.size() == 2 && slots[0].type == pointer && slots[1].type == pointer,
            "retain pointed-to const in both slots");
      if (slots.size() == 2) {
        const auto local = in.ast.get<ast::LocalVar>(slots[1].decl);
        const auto read_slot = [&](ast::NodeId id) {
          const auto read = in.ast.get<ast::ImplicitConversion>(id);
          return in.ast.get<ast::LocalRef>(read.operand.id).local;
        };
        const auto statements = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
        const auto loop = in.ast.get<ast::While>(statements[1].id);
        const auto expr = in.ast.get<ast::ExprStmt>(loop.body.id);
        const auto step = in.ast.get<ast::Unary>(in.ast.get<ast::ImplicitConversion>(expr.expr.id).operand.id);
        check(step.op == ast::UnaryOp::pre_inc && step.info.type == pointer &&
              step.info.category == ast::ValueCategory::prvalue &&
              in.ast.get<ast::LocalRef>(step.operand.id).local == 1 &&
              input.region.site(fn.begin + statements[1].at + loop.condition.at).offset == text.find("*end)"),
              "test the pointed-to byte and advance the local copy");
        const auto diff = in.ast.get<ast::Binary>(returned_expression(in, fn));
        check(read_slot(local.init.id) == 0 && diff.op == ast::BinaryOp::sub &&
              diff.info.type == ast::builtin(in, target.ptrdiff_type) &&
              read_slot(diff.lhs.id) == 1 && read_slot(diff.rhs.id) == 0 && diff.rhs.at == 2,
              "copy the parameter and form a signed ptrdiff_t in source order");
      }
    }
  }
  for (const auto text : {"int f(int *p) { return *(p + 0); }", "int f(int *p) { return *p + 1; }",
                          "int f(int *p, int n) { n += *p; return n; }",
                          "int f(int *p) { return 3 * *(p - 1U); }",
                          "int f(char *p) { const char *q = p; return *q != 0; }",
                          "int f(void) { char a[] = \"ab\"; a[1] = 'x'; return a[1]; }"}) {
    const auto input = pp::preprocess(session, text, "/c23-unit/indirect.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
  }

  // N3096 §§6.5.6 and 6.5.16.2. A const pointee does not prevent
  // updating the pointer. Keep an unsigned index integral through -=.
  for (const auto spelling : {"char", "unsigned char", "int", "unsigned int"}) {
    const auto text = std::format("void f(const {} *p, unsigned n) {{ p += n; p -= n; }}", spelling);
    const auto input = pp::preprocess(session, text, "/c23-unit/offset.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (!tu || tu->size() != 1 || !tu->front().definition) continue;
    const auto& fn = *tu->front().definition;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    check(stmts.size() == 2 && slots.size() == 2, text);
    if (stmts.size() != 2 || slots.size() != 2) continue;
    for (std::size_t i = 0; i < stmts.size(); ++i) {
      const auto expr = in.ast.get<ast::ExprStmt>(stmts[i].id).expr;
      const auto discard = in.ast.get<ast::ImplicitConversion>(expr.id);
      const auto update = in.ast.get<ast::ScalarAssign>(discard.operand.id);
      const auto index = in.ast.get<ast::ImplicitConversion>(update.rhs.id);
      check(discard.conversion == ast::ConversionKind::to_void &&
            update.op == (i == 0 ? ast::AssignOp::add : ast::AssignOp::sub) &&
            update.computation == slots[0].type && update.info.type == slots[0].type &&
            in.ast.get<ast::LocalRef>(update.lhs.id).local == 0 && update.rhs.at == 2 &&
            index.conversion == ast::ConversionKind::lvalue_to_rvalue && index.info.type == slots[1].type &&
            in.ast.get<ast::LocalRef>(index.operand.id).local == 1, text);
    }
  }

  // N3096 §§6.2.1, 6.2.3, 6.7, 6.7.6.3 and 6.7.8. Retain the
  // written typedef chain while comparing the canonical function types.
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto alias_input = pp::preprocess(session,
      "#include \"types.h\"\n"
      "typedef signed int Alias;\n"
      "int accept(int input, long offset);\n"
      "Alias echo(Alias Alias) { return Alias; }\n",
      "/c23-unit/alias-client.c");
  const auto alias_tu = analyze(alias_input.region, owner);
  check(alias_input.diags.empty() && alias_tu && alias_tu->size() == 3 && alias_tu->back().definition,
        "builtin alias declarations do not emit functions and their names are usable in direct prototypes");
  if (alias_tu && alias_tu->size() == 3 && alias_tu->back().definition) {
    const auto& header = alias_tu->front();
    const auto& repeated = (*alias_tu)[1];
    const auto& definition = alias_tu->back();
    const auto params = in.seqs.elements(header.declaration.params);
    const auto written = in.seqs.elements(definition.declaration.params);
    const auto canonical = in.types.get<ast::TFunction>(header.declaration.type);
    const auto canonical_params = in.seqs.elements(canonical.params);
    check(header.group.identity == repeated.group.identity && header.declaration.type == repeated.declaration.type &&
          canonical_params.size() == 2 && canonical_params[0] == int_type &&
          canonical_params[1] == ast::builtin(in, ast::Builtin::long_),
          "same-type typedef redefinition and macro-expanded long preserve the prototype's canonical type");
    if (params.size() == 2 && written.size() == 1) {
      check(in.types.is<ast::STypedef>(params[0].type) && in.types.is<ast::STypedef>(params[1].type) &&
            params[0].type == written[0].type && in.names.spelling(written[0].name) == "Alias" &&
            in.canonical(written[0].type) == int_type,
            "written alias type is retained even when a parameter of the same spelling hides the outer name");
    } else {
      check(false, "keep the written parameters in the prototype and definition");
    }
  }
  const auto typedef_only = pp::preprocess("typedef int Alias, Other;", "typedef-only.c");
  const auto empty_alias_unit = analyze(typedef_only.region, owner);
  check(typedef_only.diags.empty() && empty_alias_unit && empty_alias_unit->empty(),
        "a translation-unit root containing only a typedef list is valid");
  const auto qualifiers = pp::preprocess(
      "typedef const int Alias; int q(Alias const x); int q(int); typedef void Empty; int zero(Empty); int zero(void);",
      "typedef-cv.c");
  const auto qualifier_unit = analyze(qualifiers.region, owner);
  check(qualifiers.diags.empty() && qualifier_unit && qualifier_unit->size() == 4,
        "aliased outer qualifications adjust normally and aliased void describes an empty prototype");
  if (qualifier_unit && qualifier_unit->size() == 4) {
    const auto& qualified = qualifier_unit->front().declaration;
    const auto params = in.seqs.elements(qualified.params);
    check(params.size() == 1 && in.canonical(params[0].type) == ast::with_cv(int_type, ast::Cv::const_) &&
          qualified.type == (*qualifier_unit)[1].declaration.type &&
          (*qualifier_unit)[2].declaration.type == (*qualifier_unit)[3].declaration.type,
          "preserve aliased object cv while adjusting the function parameter type");
  }
  const auto chain_input = pp::preprocess(
      "typedef const int Base; typedef Base volatile Word; const Word typedef Last; "
      "typedef volatile const int Last; typedef Last Last; int f(Last named); int f(int);",
      "typedef-chain.c");
  const auto chain = analyze(chain_input.region, owner);
  check(chain_input.diags.empty() && chain && chain->size() == 2 &&
        chain->front().declaration.type == chain->back().declaration.type,
        "chained aliases preserve canonical type and admit an equal redeclaration");
  if (chain && chain->size() == 2) {
    const auto params = in.seqs.elements(chain->front().declaration.params);
    const auto synonym = [&](ast::QualType type) -> std::optional<ast::STypedef> {
      if (!in.types.is<ast::STypedef>(type)) return std::nullopt;
      return in.types.get<ast::STypedef>(type);
    };
    check(params.size() == 1 && in.canonical(params[0].type) == ast::with_cv(int_type, ast::Cv::const_volatile),
          "the written parameter retains the full qualifier union across the chain");
    if (params.size() == 1) {
      const auto last = synonym(params[0].type);
      const auto word = last ? synonym(last->type) : std::nullopt;
      const auto base = word ? synonym(word->type) : std::nullopt;
      check(last && word && base && last->alias != word->alias && word->alias != base->alias &&
            last->alias != base->alias && ast::cv_of(last->type) == ast::Cv::const_ &&
            ast::cv_of(word->type) == ast::Cv::volatile_ && base->type == ast::with_cv(int_type, ast::Cv::const_),
            "retain each alias in source order with the qualifiers written at its use");
    }
  }

  const auto pointer_input = pp::preprocess(
      "typedef int Scalar; typedef Scalar Word; int read(const int *); "
      "Word read(const Word p[]) { return *p; }", "typedef-pointer.c");
  const auto pointer_tu = analyze(pointer_input.region, owner);
  check(pointer_input.diags.empty() && pointer_tu && pointer_tu->size() == 2 && pointer_tu->back().definition &&
        pointer_tu->front().declaration.entity == pointer_tu->back().declaration.entity &&
        pointer_tu->front().declaration.type == pointer_tu->back().declaration.type,
        "an adjusted array of a qualified alias agrees with a pointer to its qualified underlying type");

  if (pointer_tu && pointer_tu->size() == 2 && pointer_tu->back().definition) {
    const auto& fn = pointer_tu->back();
    const auto params = in.seqs.elements(fn.declaration.params);
    const auto slots = in.seqs.elements(fn.definition->body.locals);
    const auto canonical = ast::pointer_to(in, ast::with_cv(int_type, ast::Cv::const_));
    check(params.size() == 1 && in.types.is<ast::TPointer>(params[0].type) &&
          in.types.is<ast::STypedef>(in.types.get<ast::TPointer>(params[0].type).pointee) &&
          in.canonical(params[0].type) == canonical && slots.size() == 1 && slots[0].type == canonical,
          "the adjusted parameter retains the written alias and uses its canonical pointer in the body");
  }

  // #3635, N3096 §§6.7.6.1 and 6.7.8. Adapt c0f5615bb to the
  // separate ordinary anchor for the pointer typedef.
  const auto record_pointer_input = pp::preprocess(session,
      "typedef struct { int value; } StreamImage; "
      "typedef const StreamImage *volatile StreamView; "
      "int read_stream(StreamView source); "
      "typedef StreamImage const *volatile StreamView; int read_stream(StreamView);",
      "/c23-unit/record-alias-pointer-typedef.c");
  const auto record_pointer = c23::analyze_translation_unit(
      in, target, ast::Compatibility::spec, owner, item, record_pointer_input.region, &arena);
  check(record_pointer_input.diags.empty() && record_pointer && record_pointer->records.size() == 2 &&
        record_pointer->functions.size() == 2 && record_pointer->objects.empty(),
        "derive one pointer alias from a complete anonymous record without creating another definition or an object");
  if (record_pointer && record_pointer->records.size() == 2 && record_pointer->functions.size() == 2) {
    const auto& first = record_pointer->functions[0];
    const auto& repeat = record_pointer->functions[1];
    const auto& record = record_pointer->records.front();
    const auto params = in.seqs.elements(first.declaration.params);
    check(first.declaration.type == repeat.declaration.type && first.group.identity == repeat.group.identity,
          "compatible pointer alias repeats preserve the function entity and canonical type");
    if (record.members.size() == 1 && record_pointer->records.back().members.empty() &&
        record_pointer->records.back().alias != ast::EntityId::none && params.size() == 1 && in.types.is<ast::STypedef>(params[0].type)) {
      const auto written = in.types.get<ast::STypedef>(params[0].type).type;
      const auto canonical_params = in.seqs.elements(in.types.get<ast::TFunction>(first.declaration.type).params);
      check(in.types.is<ast::TPointer>(written) && ast::cv_of(written) == ast::Cv::volatile_ &&
            canonical_params.size() == 1 &&
            canonical_params.front() == ast::pointer_to(in, in.qualified(record.type, ast::Cv::const_)),
            "preserve written pointer qualification and adjust the canonical parameter");
      if (in.types.is<ast::TPointer>(written)) {
        const auto pointee = in.types.get<ast::TPointer>(written).pointee;
        check(in.types.is<ast::STypedef>(pointee) &&
              in.canonical(pointee) == in.qualified(record.type, ast::Cv::const_),
              "retain the written pointee typedef, qualifier and original anonymous record identity");
      }
    } else {
      check(false, "preserve the complete record and the written parameter alias");
    }
  }
  const auto mixed_aliases = pp::preprocess(session,
      "typedef struct Entry { int value; } Entry; typedef Entry Copy, *const Link, *Next; "
      "typedef const Copy *View; typedef const struct Entry *View; "
      "int check(Link, View); int check(Next, const struct Entry *);", "/c23-unit/entry-alias.c");
  const auto linked = analyze(mixed_aliases.region, owner);
  check(mixed_aliases.diags.empty() && linked && linked->size() == 2 &&
        linked->front().declaration.type == linked->back().declaration.type,
        "each comma starts with the original record type and both tag and synonym identify its pointee");

  // N3096 §§6.7.6.1, 6.7.6.3 and 6.7.8. Pointer and pointee
  // qualifiers participate differently in function compatibility.
  // N3096 §§6.2.3, 6.7.2.3, 6.7.6.1 and 6.7.8 (#3544). Adapt 77e2ff7eb.
  const auto named_pointer_input = pp::preprocess(
      "struct Token; typedef const struct Token *volatile Token; "
      "int inspect(Token source); struct Token { int value; }; "
      "typedef struct Token const *volatile Token; int inspect(Token source); "
      "typedef struct Later *Later; int observe(Later source); struct Later { int value; };",
      "named-pointer-typedef.c");
  const auto named = analyze(named_pointer_input.region, owner);
  const auto named_other = analyze(named_pointer_input.region, other_owner);
  check(named_pointer_input.diags.empty() && named && named->size() == 3 && named_other && named_other->size() == 3,
        "named struct pointer aliases introduce or reuse tags and can name types in prototypes");
  if (named && named->size() == 3 && named_other && named_other->size() == 3) {
    check((*named)[0].group.identity == (*named)[1].group.identity &&
          (*named)[0].declaration.type == (*named)[1].declaration.type,
          "completing a tag and repeating its qualified pointer typedef preserves the function's type");
    const auto params = in.seqs.elements((*named)[0].declaration.params);
    const auto other_params = in.seqs.elements((*named_other)[0].declaration.params);
    if (params.size() == 1 && other_params.size() == 1 && in.types.is<ast::STypedef>(params[0].type)) {
      const auto alias = in.types.get<ast::STypedef>(params[0].type);
      const auto parameter = in.seqs.elements(in.types.get<ast::TFunction>((*named)[0].declaration.type).params);
      check(ast::is_pointer(in, alias.type) && ast::cv_of(alias.type) == ast::Cv::volatile_ &&
            ast::is_pointer(in, other_params[0].type) && parameter.size() == 1 &&
            ast::cv_of(parameter[0]) == ast::Cv::none &&
            ast::cv_of(ast::pointee_of(in, alias.type)) == ast::Cv::const_ &&
            in.types.is<ast::TClass>(ast::pointee_of(in, alias.type)) &&
            ast::pointee_of(in, alias.type) != ast::pointee_of(in, other_params[0].type),
            "written pointer CV and pointee CV stay independent, with distinct local tags in different units");
    } else {
      check(false, "the parameter retains its written named pointer alias");
    }
  }

  const auto pointer_typedef_input = pp::preprocess(
      "typedef void *Timer; int inspect(Timer); int inspect(void *); "
      "typedef const int Base; typedef Base *volatile const Address; "
      "typedef const int *const volatile Address; typedef Address Address; "
      "int read(Address source); int read(const int *);",
      "pointer-typedef.c");
  const auto pointer_typedefs = analyze(pointer_typedef_input.region, owner);
  check(pointer_typedef_input.diags.empty() && pointer_typedefs && pointer_typedefs->size() == 4,
        "single pointer typedefs of void and builtin aliases support compatible explicit-pointer prototypes");
  if (pointer_typedefs && pointer_typedefs->size() == 4) {
    check((*pointer_typedefs)[0].declaration.type == (*pointer_typedefs)[1].declaration.type &&
          (*pointer_typedefs)[0].group.identity == (*pointer_typedefs)[1].group.identity &&
          (*pointer_typedefs)[2].declaration.type == (*pointer_typedefs)[3].declaration.type &&
          (*pointer_typedefs)[2].group.identity == (*pointer_typedefs)[3].group.identity,
          "adjust a qualified pointer parameter without changing its pointee qualification or function identity");
    const auto params = in.seqs.elements((*pointer_typedefs)[2].declaration.params);
    check(params.size() == 1 && in.types.is<ast::STypedef>(params[0].type),
          "retain the pointer typedef as the parameter's written type");
    if (params.size() == 1 && in.types.is<ast::STypedef>(params[0].type)) {
      const auto written = in.types.get<ast::STypedef>(params[0].type).type;
      check(in.types.is<ast::TPointer>(written) && ast::cv_of(written) == ast::Cv::const_volatile,
            "post-star qualifiers apply to the new pointer");
      if (in.types.is<ast::TPointer>(written)) {
        const auto pointee = in.types.get<ast::TPointer>(written).pointee;
        check(in.types.is<ast::STypedef>(pointee) &&
              in.canonical(pointee) == ast::builtin(in, ast::Builtin::int_, ast::Cv::const_),
              "the pointed-to type retains its builtin alias and qualification");
      }
    }
  }

  const auto alias_definition = pp::preprocess(
      "typedef int *P; typedef P Link; int first(int *); int first(const Link start) { return start[0]; }",
      "pointer-typedef-definition.c");
  const auto alias_function = analyze(alias_definition.region, owner);
  check(alias_definition.diags.empty() && alias_function && alias_function->size() == 2 &&
        alias_function->back().definition &&
        alias_function->front().declaration.type == alias_function->back().declaration.type,
        "a const-qualified pointer synonym matches the unqualified pointer prototype");
  if (alias_function && alias_function->size() == 2 && alias_function->back().definition) {
    const auto slots = in.seqs.elements(alias_function->back().definition->body.locals);
    check(slots.size() == 1 && slots[0].type == ast::with_cv(ast::pointer_to(in, int_type), ast::Cv::const_),
          "qualifying the alias makes the pointer slot const without qualifying the int");
  }

  for (const auto text : {"void *identity(void *p) { return p; }",
                          "const int *view(int *p) { return p; }",
                          "int *empty(void) { return 0; }",
                          "const void *erase(const int *p) { return p; }",
                          "int *get(void); int read(void) { return *get(); }",
                          "int *get(void); int use(int *); int read(void) { return use(get()); }",
                          "int *get(void); void ignore(void) { get(); }"}) {
    const auto input = pp::preprocess(session, text, "/c23-unit/pointer-use.c");
    const auto functions = analyze(input.region, owner);
    check(input.diags.empty() && functions && !functions->empty() && functions->back().definition, text);
  }

  // #3546, N3096 §§6.7.6.3 and 6.7.12. GNU suffixes are declaration facts.
  // Adapt the raw and expanded prototype controls from bc5b254a6.
  const auto attributes_input = pp::preprocess(pointer_session,
      "#define PROMISE __attribute__((__nothrow__))\n"
      "int annotated(void) __attribute__((,__nothrow__(),nothrow,)) __attribute((nothrow));\n"
      "int annotated(void);\n"
      "int annotated(void) { return 23; }\n"
      "int expanded(void) PROMISE;\n"
      "int empty_attributes(void) __attribute__(());\n",
      "/c23-unit/gnu-nothrow.c");
  const auto attributed = analyze(attributes_input.region, owner);
  check(attributes_input.diags.empty() && attributed && attributed->size() == 5,
        "read common raw and macro-produced GNU nothrow function prototype suffixes");
  if (attributed && attributed->size() == 5) {
    const auto& first = (*attributed)[0];
    const auto& plain = (*attributed)[1];
    const auto& definition = (*attributed)[2];
    const auto& macro = (*attributed)[3];
    const auto& empty = (*attributed)[4];
    const auto attrs = in.seqs.elements(first.declaration.attributes);
    check(first.gnu_nothrow_tokens.size() == 3 && attrs.size() == 3 &&
          in.ast.width(attrs[0]) == 3 && in.ast.width(attrs[1]) == 1 && in.ast.width(attrs[2]) == 1 &&
          in.names.spelling(in.ast.get<ast::Attribute>(attrs[0]).name) == "__nothrow__" &&
          in.names.spelling(in.ast.get<ast::Attribute>(attrs[1]).name) == "nothrow" &&
          in.names.spelling(in.ast.get<ast::Attribute>(attrs[2]).scope) == "gnu" &&
          attributes_input.region.spelling(attributes_input.region.tokens[first.gnu_nothrow_tokens.front()]) == "__nothrow__",
          "retain shared AST attributes and the exact source tokens for accepted spellings");
    check(!first.gnu_nothrow_tokens.empty() &&
          first.group.first_gnu_nothrow == ast::Loc{item, first.gnu_nothrow_tokens.front()} &&
          plain.group.first_gnu_nothrow == first.group.first_gnu_nothrow &&
          definition.group.first_gnu_nothrow == first.group.first_gnu_nothrow && definition.definition &&
          first.declaration.type == plain.declaration.type && first.declaration.type == definition.declaration.type &&
          in.types.get<ast::TFunction>(first.declaration.type).noexcept_ == ast::bool_value(in, false) &&
          in.seqs.size(plain.declaration.attributes) == 0 && in.seqs.size(definition.declaration.attributes) == 0,
          "a plain redeclaration and definition retain the first nothrow fact without changing C function type");
    check(macro.gnu_nothrow_tokens.size() == 1 && in.seqs.size(macro.declaration.attributes) == 1 &&
          attributes_input.region.locs[macro.gnu_nothrow_tokens.front()].expansion != 0 &&
          empty.gnu_nothrow_tokens.empty() && in.seqs.size(empty.declaration.attributes) == 0,
          "retain actual macro source attribution and leave the empty GNU attribute list without a fact");
  }

  const auto siblings = pp::preprocess(session,
      "static inline int left(void) __attribute__((nothrow)), right(void);\n"
      "static inline int left(void); static int right(void);\n"
      "static int left(void) { return 0; }\n", "/c23-unit/siblings.c");
  const auto list = analyze(siblings.region, owner);
  check(siblings.diags.empty() && list && list->size() == 5, "GNU suffix on one declarator in a shared declaration");
  if (list && list->size() == 5) {
    const auto anchor = list->front().group.first_gnu_nothrow;
    check(anchor && (*list)[2].group.first_gnu_nothrow == anchor && list->back().group.first_gnu_nothrow == anchor &&
          !(*list)[1].group.first_gnu_nothrow && !(*list)[3].group.first_gnu_nothrow &&
          (*list)[1].gnu_nothrow_tokens.empty() && in.seqs.size((*list)[1].declaration.attributes) == 0,
          "only left inherits the nothrow promise across inline and plain declarations");
  }

  // #3551, N3096 §§6.2.1, 6.7.2.3 and 6.7.6.3. Adapt ea13be6c5.
  const auto direct_tag_input = pp::preprocess(session,
      "#define SENSOR struct Sensor\n"
      "struct Sensor; typedef const struct Sensor *Handle;\n"
      "int observe(Handle);\n"
      "int observe(SENSOR const *volatile sample);\n"
      "struct Sensor { int level; };\n"
      "int observe(const struct Sensor *);\n"
      "int separate(int Sensor, struct Sensor *value);\n",
      "/c23-unit/known-prototype-tag.c");
  const auto direct_tag = analyze(direct_tag_input.region, owner);
  check(direct_tag_input.diags.empty() && direct_tag && direct_tag->size() == 4,
        "reuse a visible tag in macro-expanded and raw pointer parameters before and after completion");
  if (direct_tag && direct_tag->size() == 4) {
    const auto& alias = (*direct_tag)[0];
    const auto& before = (*direct_tag)[1];
    const auto& after = (*direct_tag)[2];
    check(alias.declaration.type == before.declaration.type && alias.declaration.type == after.declaration.type &&
          alias.group.identity == before.group.identity && alias.group.identity == after.group.identity,
          "the alias and direct parameter declarations reconcile to one C type and function entity");
    const auto object_params = in.seqs.elements(before.declaration.params);
    const auto raw_params = in.seqs.elements(after.declaration.params);
    const auto& region = direct_tag_input.region;
    check(object_params.size() == 1 && raw_params.size() == 1 &&
          in.names.spelling(object_params[0].name) == "sample" &&
          object_params[0].type == ast::with_cv(raw_params[0].type, ast::Cv::volatile_) &&
          region.locs[before.begin + 4].expansion != 0 &&
          region.spelling(region.tokens[before.begin + 4]) == "Sensor",
          "macro tag originates in the expansion and written pointer volatility stays on the parameter object");
  }

  // #3656, N3096 §§6.3.2.1, 6.5.2.2 and 6.7.6.3. Adapt 97794d497
  // and e4a4f12c3 to the shared expression parser's typed call arguments.
  constexpr std::string_view pointer_forward_source =
      "typedef const struct Beacon *Observe;\n"
      "int inspect(int, Observe);\n"
      "int relay(int value, Observe const input) { return inspect(value, input); }\n";
  const auto pointer_forward_input = pp::preprocess(pointer_session, pointer_forward_source, "/c23-unit/pointer-relay.c");
  const auto pointer_forward = analyze(pointer_forward_input.region, owner);
  check(pointer_forward_input.diags.empty() && pointer_forward && pointer_forward->size() == 2 &&
        pointer_forward->back().definition, "an incomplete record pointer can be forwarded through a typed C call");
  if (pointer_forward && pointer_forward->size() == 2 && pointer_forward->back().definition) {
    const auto& definition = *pointer_forward->back().definition;
    const auto call = in.ast.get<ast::Call>(returned_expression(in, definition));
    const auto arguments = in.ast.children(call.args);
    check(call.function == pointer_forward->front().declaration.entity && arguments.size() == 2,
          "forward the int and the second-slot pointer to the original declaration");
    if (arguments.size() == 2) {
      const auto integer = in.ast.get<ast::ImplicitConversion>(arguments[0].id);
      const auto integer_slot = in.ast.get<ast::LocalRef>(integer.operand.id);
      check(integer.conversion == ast::ConversionKind::lvalue_to_rvalue && integer_slot.local == 0 &&
            ast::builtin_of(in, integer.info.type) == ast::Builtin::int_, "forward the first int slot unchanged");
      const auto read = in.ast.get<ast::ImplicitConversion>(arguments[1].id);
      const auto slot = in.ast.get<ast::LocalRef>(read.operand.id);
      check(read.conversion == ast::ConversionKind::lvalue_to_rvalue && slot.local == 1 &&
            ast::cv_of(slot.info.type) == ast::Cv::const_ && ast::is_pointer(in, read.info.type) &&
            read.info.type == ast::without_cv(slot.info.type) &&
            ast::cv_of(ast::pointee_of(in, read.info.type)) == ast::Cv::const_,
            "read the second pointer slot, dropping only its own const and preserving pointee const");
    }
  }
  const auto direct_forward = pp::preprocess(pointer_session,
      "struct Known; int take(struct Known *); int f(struct Known *v) { return take(v); }",
      "/c23-unit/direct-forward.c");
  const auto direct_relay = analyze(direct_forward.region, owner);
  check(direct_forward.diags.empty() && direct_relay && direct_relay->size() == 2 &&
        direct_relay->back().definition && direct_relay->back().declaration.type == direct_relay->front().declaration.type,
        "the same direct tagged pointer passes through the first slot without a complete definition");

  // #4461. N3096 §§6.3.2.3 and 6.5.16.1. Qualify the existing
  // nominal pointee only after reading the unqualified pointer.
  {
    constexpr std::string_view text =
        "struct S; int take(const struct S *); int f(struct S *slot) { return take(slot); }";
    const auto input = pp::preprocess(pointer_session, text, "/c23-unit/qualified-forward.c");
    const auto unit = analyze(input.region, owner);
    check(input.diags.empty() && unit && unit->size() == 2 && unit->back().definition, text);
    if (unit && unit->size() == 2 && unit->back().definition) {
      const auto call = in.ast.get<ast::Call>(returned_expression(in, *unit->back().definition));
      const auto args = in.ast.children(call.args);
      check(args.size() == 1 && call.function == unit->front().declaration.entity, text);
      if (args.size() == 1) {
        const auto qualify = in.ast.get<ast::ImplicitConversion>(args[0].id);
        check(qualify.conversion == ast::ConversionKind::qualification && qualify.operand.at == 0 &&
              in.ast.is<ast::ImplicitConversion>(qualify.operand.id), text);
        if (in.ast.is<ast::ImplicitConversion>(qualify.operand.id)) {
          const auto read = in.ast.get<ast::ImplicitConversion>(qualify.operand.id);
          const auto record = ast::pointee_of(in, read.info.type);
          const auto qualified = ast::pointer_to(in, ast::with_cv(record, ast::Cv::const_));
          check(read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
                in.ast.get<ast::LocalRef>(read.operand.id).local == 0 && ast::cv_of(record) == ast::Cv::none &&
                in.types.is<ast::TClass>(record) && qualify.info.type == qualified &&
                qualify.info.category == ast::ValueCategory::prvalue && in.ast.width(args[0].id) == 1,
                "qualification adds const to the same opaque record at the argument");
        }
      }
    }
  }

  // #4461. N3096 §§6.3.2.1, 6.5.2.2, 6.8.6.4 and 6.9.1.
  for (const bool pair : {false, true}) {
    const std::string_view text = pair ?
        "struct Job { int id; }; void attach(const struct Job *, struct Job *); "
        "void relay(struct Job *first, const struct Job *const second) { attach(second, first); return; }" :
        "struct Job; void attach(struct Job *); void relay(struct Job *first) { attach(first); }";
    const auto input = pp::preprocess(pointer_session, text, "/c23-unit/void-relay.c");
    const auto unit = analyze(input.region, owner);
    check(input.diags.empty() && unit && unit->size() == 2 && unit->back().definition, text);
    if (!unit || unit->size() != 2 || !unit->back().definition) continue;
    const auto& fn = *unit->back().definition;
    const auto body = in.ast.children(in.ast.get<ast::Compound>(fn.body.tree).stmts);
    const auto count = pair ? 2u : 1u;
    check(body.size() == count && in.ast.is<ast::ExprStmt>(body[0].id) &&
          (!pair || (in.ast.is<ast::Return>(body[1].id) &&
                     in.ast.get<ast::Return>(body[1].id).value.id == ast::NodeId::none)), text);
    if (body.size() != count || !in.ast.is<ast::ExprStmt>(body[0].id)) continue;
    const auto expr = in.ast.get<ast::ExprStmt>(body[0].id).expr;
    check(in.ast.is<ast::Call>(expr.id), "a discarded void call needs no result conversion");
    if (!in.ast.is<ast::Call>(expr.id)) continue;
    const auto call = in.ast.get<ast::Call>(expr.id);
    const auto args = in.ast.children(call.args);
    check(call.function == unit->front().declaration.entity && ast::is_void(in, call.info.type) && args.size() == count,
          "the void call retains its declaration and arity");
    for (unsigned i = 0; i < args.size(); ++i) {
      const auto slot = count - 1 - i;
      const auto cv = slot == 1 ? ast::Cv::const_ : ast::Cv::none;
      const auto read = in.ast.get<ast::ImplicitConversion>(args[i].id);
      const auto ref = in.ast.get<ast::LocalRef>(read.operand.id);
      check(read.conversion == ast::ConversionKind::lvalue_to_rvalue && ref.local == slot &&
            ast::cv_of(ref.info.type) == cv && read.info.type == ast::without_cv(ref.info.type) &&
            ast::cv_of(ast::pointee_of(in, read.info.type)) == cv &&
            input.region.site(fn.begin + body[0].at + expr.at + args[i].at).offset == text.rfind(slot ? "second" : "first"),
            "read the written parameter in argument order, preserving pointee qualifiers");
    }
  }

  // #3554, N3096 §§6.7.3 and 6.7.6.3. Adapt d53ed53ad for the C session.
  const auto restricted_input = pp::preprocess(pointer_session,
      "#define RESTRICT __restrict__\n"
      "struct Reading;\n"
      "int inspect(const struct Reading *RESTRICT value, void *__restrict opaque);\n"
      "int inspect(const struct Reading *, void *);\n"
      "int read(int *__restrict cell);\n"
      "int read(int *cell) { return *cell; }\n",
      "/c23-unit/restrict-prototype.c");
  const auto restricted = analyze(restricted_input.region, owner);
  check(restricted_input.diags.empty() && restricted && restricted->size() == 4,
        "accept macro-produced outer qualifiers in compatible C prototypes followed by a plain definition");
  if (restricted && restricted->size() == 4) {
    check((*restricted)[0].declaration.type == (*restricted)[1].declaration.type &&
          (*restricted)[0].group.identity == (*restricted)[1].group.identity &&
          (*restricted)[2].declaration.type == (*restricted)[3].declaration.type && (*restricted)[3].definition,
          "outermost restrict does not split prototype types or change plain-body compilation");
    const auto token = (*restricted)[0].begin + 7;
    check(restricted_input.region.locs[token].expansion != 0 &&
          restricted_input.region.spelling(restricted_input.region.tokens[token]) == "__restrict__",
          "the GNU spelling retains the invocation's macro expansion");
  }
  const auto row_input = pp::preprocess(pointer_session,
      "int visit(int (*restrict p)[3]); int visit(int (*__restrict)[3]); "
      "int visit(int (*p)[3]); int visit(int p[][3]);", "/c23-unit/restrict-row.c");
  const auto row_visits = analyze(row_input.region, owner);
  check(row_input.diags.empty() && row_visits && row_visits->size() == 4 &&
        std::ranges::all_of(*row_visits, [&](const auto& visit) {
          return visit.group.identity == row_visits->front().group.identity &&
                 visit.declaration.type == row_visits->front().declaration.type;
        }), "outer restrict on named or unnamed row pointers preserves the adjusted array signature");
  // #3665. N3096 §§6.2.1/4,7, 6.2.7, 6.7.6.1 and 6.7.6.3/14.
  // Adapt fde7c999b to the C23 preprocessing session.
  const auto direct_callbacks_input = pp::preprocess(pointer_session,
      "typedef long Rank;\n"
      "typedef int (*Read)(Rank, void *, char **);\n"
      "int attach(Read cb, void *state);\n"
      "int attach(int (*const volatile Rank)(Rank metric, void *state, char **items), void *state);\n"
      "int attach(int (*)(long, void *, char **), void *);\n"
      "int empty(int (*)(void)); int empty(int (*)());\n"
      "int separate(int (*left)(int Rank), Rank right);\n",
      "/c23-unit/direct-callbacks.c");
  const auto direct_callbacks = analyze(direct_callbacks_input.region, owner);
  check(direct_callbacks_input.diags.empty() && direct_callbacks && direct_callbacks->size() == 6,
        "recognize direct named and unnamed grouped callbacks, with their own prototype scope");
  if (direct_callbacks && direct_callbacks->size() == 6) {
    const auto& functions = *direct_callbacks;
    const auto& plain = functions[0];
    const auto& written = functions[1];
    const auto& unnamed = functions[2];
    check(plain.declaration.type == written.declaration.type && plain.declaration.type == unnamed.declaration.type &&
          plain.group.identity == written.group.identity && plain.group.identity == unnamed.group.identity &&
          functions[3].declaration.type == functions[4].declaration.type,
          "grouped callback forms reconcile with the named typedef and empty child lists reconcile with void");
    check(unnamed.written_parameters.size() == 2 && unnamed.written_parameters[0].callback &&
          !unnamed.written_parameters[0].name && unnamed.written_parameters[0].callback_parameters.size() == 3,
          "an abstract grouped pointer has a nested prototype but no synthetic parameter name");
    const auto& region = direct_callbacks_input.region;
    const auto spelling = [&](ast::u32 token) { return region.spelling(region.tokens[token]); };
    check(written.written_parameters.size() == 2 && in.seqs.elements(written.declaration.params).size() == 2,
          "only the two enclosing parameters participate in the outer function");
    if (written.written_parameters.size() == 2) {
      const auto& callback = written.written_parameters[0];
      const auto& state = written.written_parameters[1];
      const auto outer_type = in.types.get<ast::TFunction>(written.declaration.type);
      const auto parameters = in.seqs.elements(outer_type.params);
      check(callback.name && spelling(*callback.name) == "Rank" && callback.callback &&
            spelling(callback.callback->open) == "(" && callback.callback->star == callback.callback->open + 1 &&
            spelling(callback.callback->star) == "*" && callback.callback->prototype_open == *callback.name + 2 &&
            spelling(callback.callback->prototype_open) == "(" && spelling(callback.end - 1) == ")" &&
            spelling(callback.begin) == "int" && state.begin == callback.end + 1,
            "keep the written group, star, name, child list and following outer parameter at their original offsets");
      check(parameters.size() == 2 && ast::is_pointer(in, parameters[0]) &&
            callback.object_type == ast::with_cv(parameters[0], ast::Cv::const_volatile) &&
            callback.callback_parameters.size() == 3,
            "only the pointer object keeps the written CV and the nested list has separate source records");
      if (parameters.size() == 2 && ast::is_pointer(in, parameters[0])) {
        const auto pointee = ast::pointee_of(in, parameters[0]);
        check(in.types.is<ast::TFunction>(pointee), "the grouped declarator points to a function");
        if (in.types.is<ast::TFunction>(pointee)) {
          const auto nested = in.types.get<ast::TFunction>(pointee);
          const std::array expected{ast::builtin(in, ast::Builtin::long_),
              ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_)),
              ast::pointer_to(in, ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_)))};
          check(nested.linkage == ast::LangLinkage::c && nested.ret == ast::builtin(in, ast::Builtin::int_) &&
                std::ranges::equal(in.seqs.elements(nested.params), expected),
                "resolve the grouped name's typedef before binding its name and preserve the nested C ABI type");
        }
      }
      if (callback.callback && callback.callback_parameters.size() == 3) {
        const auto& first = callback.callback_parameters[0];
        const auto& second = callback.callback_parameters[1];
        check(first.name && spelling(*first.name) == "metric" && first.begin == callback.callback->prototype_open + 1 &&
              second.name && state.name && *second.name != *state.name &&
              spelling(*second.name) == "state" && spelling(*state.name) == "state",
              "a child formal retains its own physical name without occupying an outer parameter slot");
      }
    }
  }
  const auto grouped_rows = pp::preprocess(pointer_session,
      "typedef int (*Visit)(void *, int, char **, char **);\n"
      "int query(void *db, Visit, void *data, char **error);\n"
      "int query(void *db, int (*visit)(void *data, int n, char **cells, char **names), void *data, char **error);\n",
      "/c23-unit/grouped-rows.c");
  const auto queries = analyze(grouped_rows.region, owner);
  check(grouped_rows.diags.empty() && queries && queries->size() == 2 &&
        queries->front().declaration.type == queries->back().declaration.type &&
        queries->back().written_parameters.size() == 4 && queries->back().written_parameters[1].callback &&
        queries->back().written_parameters[1].callback_parameters.size() == 4,
        "the second formal's callback scope ends before its context and error parameters");
  const auto restricted_callback = pp::preprocess(pointer_session,
      "typedef int (*Handler)(int *restrict p); int invoke(Handler); "
      "typedef int (*Plain)(int *p); int invoke(Plain);", "/c23-unit/restrict-handler.c");
  const auto handlers = analyze(restricted_callback.region, owner);
  check(restricted_callback.diags.empty() && handlers && handlers->size() == 2 &&
        handlers->front().declaration.type == handlers->back().declaration.type,
        "a callback signature adjusts its own outer restriction independently of the accepting function");

  // #3559. GNU nonnull is a declaration extension distinct from N3096
  // §6.7.12. Apply §6.7.6.3 parameter adjustment before indexing (5ed1e6399).
  const auto nonnull_input = pp::preprocess(pointer_session,
      "struct Sensor;\n"
      "#define SLOT 3U\n"
      "#define POINTER_INDICES(...) __attribute__((__nonnull__(__VA_ARGS__)))\n"
      "int guarded(const char *, int, const struct Sensor *) "
      "__attribute__((nothrow, nonnull(3, 1, 3))) POINTER_INDICES(SLOT);\n"
      "int guarded(const char *, int, const struct Sensor *);\n"
      "int array_slot(int samples[*], void *) __attribute__((nonnull(1, 2)));\n",
      "/c23-unit/gnu-nonnull.c");
  const auto nonnull = analyze(nonnull_input.region, owner);
  check(nonnull_input.diags.empty() && nonnull && nonnull->size() == 3,
        "accept raw and macro-produced nonnull indices on fixed pointer slots, including adjusted arrays");
  if (nonnull && nonnull->size() == 3) {
    const auto& first = (*nonnull)[0];
    const auto& plain = (*nonnull)[1];
    const auto attrs = in.seqs.elements(first.declaration.attributes);
    check(first.gnu_nothrow_tokens.size() == 1 && first.gnu_nonnull_tokens.size() == 2 && attrs.size() == 3 &&
          first.declaration.type == plain.declaration.type && first.group.identity == plain.group.identity &&
          plain.gnu_nonnull_tokens.empty() && in.seqs.size(plain.declaration.attributes) == 0,
          "keep nothrow and nonnull source facts separate without changing the plain prototype type or entity");
    if (attrs.size() == 3 && first.gnu_nonnull_tokens.size() == 2) {
      const auto written = in.ast.get<ast::Attribute>(attrs[1]);
      const auto args = in.ast.children(written.args);
      const std::array<ast::u64, 3> expected{3, 1, 3};
      check(in.names.spelling(written.name) == "nonnull" && args.size() == expected.size() &&
            in.ast.width(attrs[1]) == 8, "preserve the nonnull argument list and full attribute span");
      if (args.size() == expected.size()) {
        for (std::size_t index = 0; index < args.size(); ++index) {
          const auto argument = in.ast.get<ast::Literal>(args[index].id);
          check(args[index].at == 2 + index * 2 && ast::int_bits(in, argument.value).lo == expected[index] &&
                in.ast.width(args[index].id) == 1, "retain an ordinary shared literal at each written ordinal token");
        }
      }
      const auto expanded = in.ast.get<ast::Attribute>(attrs[2]);
      const auto macro_args = in.ast.children(expanded.args);
      const auto attribute_token = first.gnu_nonnull_tokens.back();
      check(in.names.spelling(expanded.name) == "__nonnull__" && macro_args.size() == 1 &&
            nonnull_input.region.locs[attribute_token].expansion != 0,
            "retain the GNU macro-origin attribute spelling");
      if (macro_args.size() == 1) {
        const auto literal = in.ast.get<ast::Literal>(macro_args.front().id);
        const auto argument_token = attribute_token + macro_args.front().at;
        check(literal.info.type == ast::builtin(in, ast::Builtin::unsigned_int) &&
              ast::int_bits(in, literal.value).lo == 3 &&
              nonnull_input.region.locs[argument_token].expansion != 0 &&
              nonnull_input.region.spelling(nonnull_input.region.tokens[argument_token]) == "3U",
              "preserve the macro-produced ordinal's ordinary C literal type and source token");
      }
    }
  }

  const auto callback_slots = pp::preprocess(pointer_session,
      "typedef int (*Callback)(int); "
      "int accept(Callback, int, int *restrict) __attribute__((nonnull(3, 1))), sibling(Callback); "
      "int accept(Callback, int, int *);", "/c23-unit/nonnull-callback.c");
  const auto callback_list = analyze(callback_slots.region, owner);
  check(callback_slots.diags.empty() && callback_list && callback_list->size() == 3 &&
        callback_list->front().gnu_nonnull_tokens.size() == 1 &&
        callback_list->front().declaration.type == callback_list->back().declaration.type &&
        (*callback_list)[1].gnu_nonnull_tokens.empty() && callback_list->back().gnu_nonnull_tokens.empty() &&
        in.seqs.size((*callback_list)[1].declaration.attributes) == 0,
        "a callback pointer is eligible and the adjacent declarator inherits no annotation");

  // C23 promotes restrict to a keyword. Keep legacy token fixtures on their original session.
  auto reject = [&]<class Problem, bool c23_tokens = false, class Predicate>(std::string_view text, std::string_view spelling,
                                                    std::optional<std::size_t> prior_offset, Predicate problem,
                                                    std::optional<ast::u32> primary_token = std::nullopt) {
    const auto input = pp::preprocess(c23_tokens ? pointer_session : session, text, "/c23-unit/error.c");
    const auto rejected = analyze(input.region, owner);
    if (rejected) {
      check(false, text);
      return;
    }
    const auto& error = rejected.error();
    const auto* failure = std::get_if<Problem>(&error.failure);
    check(failure && problem(*failure) && error.at.item == item && error.at.offset < input.region.tokens.size() &&
          input.region.spelling(input.region.tokens[error.at.offset]) == spelling &&
          (!primary_token || error.at.offset == *primary_token) &&
          error.previous.has_value() == prior_offset.has_value() &&
          (!error.previous || (error.previous->item == item && error.previous->offset < input.region.locs.size() &&
                               input.region.locs[error.previous->offset].offset == *prior_offset)), text);
  };
  // #3665. The closing parenthesis ends the nested scope, then the
  // grouped identifier becomes visible to following outer parameters.
  reject.operator()<c23::PrototypeError, true>(
      "typedef long Rank; int f(int Rank, int (*cb)(Rank));", "Rank", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unsupported_parameter_type;
      }, 16);
  reject.operator()<c23::PrototypeError, true>(
      "typedef long Rank; int f(int (*Rank)(Rank), Rank);", "Rank", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unsupported_parameter_type;
      }, 16);
  reject.operator()<c23::PrototypeError, true>(
      "int f(int (*cb)(int slot, int slot));", "slot", 20, [](auto error) {
        return error.problem == c23::PrototypeProblem::repeated_parameter_name;
      }, 13);
  reject.operator()<c23::PrototypeError, true>(
      "int f(int (*restrict cb)(int));", "restrict", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::restricted_callback_pointer;
      }, 6);
  reject.operator()<c23::FunctionDeclarationError, true>(
      "int f(int (*cb)(const int*)); int f(int (*cb)(int*));", "f", 4, [](auto error) {
        return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
      }, 16);
  reject.operator()<c23::PrototypeError, true>(
      "int f(int (*cb)(int values[]));", "[", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unsupported_parameter_declarator;
      }, 11);
  reject.operator()<c23::PrototypeError, true>(
      "int f(int (*cb)(int (*nested)(int)));", "(", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unsupported_parameter_declarator;
      }, 10);
  reject.operator()<c23::PrototypeError, true>(
      "int f(int (*cb)(int)) { return 0; }", "(", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unsupported_callback_parameter_definition;
      }, 4);
  reject.operator()<c23::PrototypeError, true>(
      "int f(int (*cb)(int, ));", ")", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::expected_parameter_type;
      }, 11);
  reject.operator()<c23::PrototypeError, true>(
      "typedef long Rank; int f(int (*cb)(int Rank, Rank));", "Rank", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unsupported_parameter_type;
      }, 16);
  reject.operator()<c23::PrototypeError, true>(
      "int f(int (*cb)(int), int cb);", "cb", 12, [](auto error) {
        return error.problem == c23::PrototypeProblem::repeated_parameter_name;
      }, 13);
  reject.operator()<c23::PrototypeError, true>(
      "typedef int Row[2]; int f(int (*cb)(Row));", "Row", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unsupported_callback_signature;
      }, 16);
  reject.operator()<c23::FunctionDeclarationError, true>(
      "typedef int (*F)(long); int f(F); int f(int (*cb)(int));", "f", 28, [](auto error) {
        return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
      }, 17);
  // #3559. Both ordinals name pointers. Diagnose missing separators
  // and missing operands at the offending token, even for consecutive commas.
  for (const auto& [args, token, at] : std::array{
           std::tuple{"1,,3", ",", 18u}, std::tuple{",1", ",", 16u}, std::tuple{"1 3", "3", 17u}}) {
    const auto text = std::format("int f(int *, int, int *) __attribute__((nonnull({})));", args);
    reject.operator()<c23::TranslationUnitProblem, true>(text, token, {}, [](auto problem) {
      return problem == c23::TranslationUnitProblem::invalid_gnu_function_attribute;
    }, at);
  }
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int f(int *) __attribute__((nonnull(1,)));", ")", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::invalid_gnu_function_attribute;
      }, 13);
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int f(int *) __attribute__((nonnull(0)));", "0", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::gnu_nonnull_parameter_index;
      });
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int f(int *) __attribute__((nonnull(4294967297UL)));", "4294967297UL", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::gnu_nonnull_parameter_index;
      });
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int f(int *, int) __attribute__((nonnull(2)));", "2", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::gnu_nonnull_parameter_type;
      });
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int f(int *, ...) __attribute__((nonnull(2)));", "2", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::gnu_nonnull_parameter_index;
      });
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int f(int *) __attribute__((nonnull));", "nonnull", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_gnu_nonnull_arguments;
      });
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int f(int *) __attribute__((nonnull(1 + 0)));", "+", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_gnu_nonnull_arguments;
      });
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int f(int *p) __attribute__((nonnull(1))) { return 0; }", "__attribute__", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_gnu_function_attribute_position;
      });
  for (const auto& [args, token] : std::array{
           std::pair{"()", ")"}, std::pair{"(-1)", "-"}, std::pair{"(1.5)", "1.5"},
           std::pair{"(18446744073709551617ULL)", "18446744073709551617ULL"}}) {
    const auto text = std::format("int f(int *) __attribute__((nonnull{}));", args);
    reject.operator()<c23::TranslationUnitProblem, true>(text, token, {}, [](auto problem) {
      return problem == c23::TranslationUnitProblem::unsupported_gnu_nonnull_arguments;
    }, 11);
  }
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int f(int *) __attribute__((nonnull(1));", ";", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::invalid_gnu_function_attribute;
      });
  reject.operator()<c23::TranslationUnitProblem>("int f(void) __attribute__((nothrow(1)));", "1", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::gnu_nothrow_arguments;
  });
  reject.operator()<c23::TranslationUnitProblem>("int f(void) __attribute__((nothrow);", ";", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::invalid_gnu_function_attribute;
  });
  reject.operator()<c23::TranslationUnitProblem>(
      "int f(void) __attribute__((nothrow __nothrow__));", "__nothrow__", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::invalid_gnu_function_attribute;
      });
  reject.operator()<c23::TranslationUnitProblem>("int f(void) __attribute__((nothrow, weak));", "weak", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::unsupported_gnu_function_attribute;
  });
  reject.operator()<c23::TranslationUnitProblem>(
      "int f(void) __attribute__((nothrow)) { return 1; }", "__attribute__", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_gnu_function_attribute_position;
      });
  reject.operator()<c23::TranslationUnitProblem>(
      "int f(void) { return 1; } int f(void) __attribute__((nothrow));", "__attribute__", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_gnu_function_attribute_position;
      });
  for (const auto& [text, token, index] : std::array{
           std::tuple{"int **const get(void);", "const", 3u},
           std::tuple{"int *const get(void);", "const", 2u},
           std::tuple{"int *volatile get(void);", "volatile", 2u},
           std::tuple{"int *volatile object;", "volatile", 2u},
           std::tuple{"int (*get)(void);", "(", 1u}}) {
    reject.operator()<c23::TranslationUnitProblem>(text, token, {}, [](auto problem) {
      return problem == c23::TranslationUnitProblem::unsupported_declarator;
    }, index);
  }
  for (const std::string_view text : {"const char *pick(int); char *pick(int);",
                                      "const char *pick(int); const int *pick(int);",
                                      "int **pick(int); int *const *pick(int);",
                                      "const char *pick(int); int pick(int);"}) {
    reject.operator()<c23::FunctionDeclarationError>(text, "pick", text.find("pick"), [](auto error) {
      return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
    });
  }
  for (const auto& [text, token] : std::array{
           std::pair{"const char *pick(int); char *f(int n) { return pick(n); }", "pick"},
           std::pair{"const int *pick(int); const char *f(int n) { return pick(n); }", "pick"},
           std::pair{"int pick(int); const char *f(int n) { return pick(n); }", "pick"},
           std::pair{"int *f(int n) { return n; }", "n"}}) {
    reject.operator()<c23::IntReturnBodyError>(text, token, {}, [](auto error) {
      return has_return_problem(error, c23::IntExpressionProblem::unsupported_pointer_assignment);
    });
  }
  reject.operator()<c23::IntReturnBodyError>("int *f(void) { return 1; }", "1", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::nonzero_pointer_assignment);
  });
  reject.operator()<c23::IntReturnBodyError>("int *get(void); int f(void) { return get(); }", "get", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unsupported_identifier_operand);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "const char *pick(int); const char *f(void) { return pick(); }", ")", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::wrong_argument_count);
  });
  reject.operator()<c23::IntReturnBodyError>("double *f(void) { return 0; }", "{", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_function_type);
  });
  reject.operator()<c23::TranslationUnitProblem>(
      "typedef int Alias; typedef long Alias;", "Alias", 12, [](auto problem) {
    return problem == c23::TranslationUnitProblem::conflicting_typedef_type;
  }, 6);
  reject.operator()<c23::TranslationUnitProblem>(
      "typedef int Alias; int Alias(void);", "Alias", 12, [](auto problem) {
    return problem == c23::TranslationUnitProblem::ordinary_name_conflict;
  }, 5);
  reject.operator()<c23::TranslationUnitProblem>(
      "int Alias(void); typedef int Alias;", "Alias", 4, [](auto problem) {
    return problem == c23::TranslationUnitProblem::ordinary_name_conflict;
  }, 8);
  reject.operator()<c23::TranslationUnitProblem>(
      "typedef const int Base; typedef Base Alias; typedef int Alias;", "Alias", 37, [](auto problem) {
    return problem == c23::TranslationUnitProblem::conflicting_typedef_type;
  }, 11);
  reject.operator()<c23::TranslationUnitProblem>(
      "typedef int Base; int Clashes(void); typedef Base Clashes;", "Clashes", 22, [](auto problem) {
    return problem == c23::TranslationUnitProblem::ordinary_name_conflict;
  }, 12);
  reject.operator()<c23::TranslationUnitProblem>(
      "typedef int Base; typedef Base Clashes; int Clashes(void);", "Clashes", 31, [](auto problem) {
    return problem == c23::TranslationUnitProblem::ordinary_name_conflict;
  }, 9);
  reject.operator()<c23::TranslationUnitProblem>(
      "typedef Missing Alias; typedef int Missing;", "Missing", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::missing_type_specifier;
  }, 1);
  reject.operator()<c23::BuiltinSpecifierError>(
      "typedef long Count; struct Mark { Count unsigned size; };", "unsigned", {}, [](auto problem) {
        return problem.problem == c23::BuiltinSpecifierProblem::incompatible;
      }, 8);
  reject.operator()<c23::BuiltinSpecifierError>(
      "typedef int Base; typedef Base unsigned Alias;", "unsigned", {}, [](auto problem) {
    return problem.problem == c23::BuiltinSpecifierProblem::incompatible;
  }, 6);
  {
    using enum c23::TranslationUnitProblem;
    for (const auto& [text, token, index, problem] : std::array{
             std::tuple{"typedef int A[0];", "0", 4u, nonpositive_array_typedef_bound},
             std::tuple{"typedef int A[-1];", "-", 4u, nonpositive_array_typedef_bound},
             std::tuple{"typedef int A[1 ? -1 : 2];", "1", 4u, nonpositive_array_typedef_bound},
             std::tuple{"typedef int A[1.5];", "1.5", 4u, unsupported_array_typedef_bound},
             std::tuple{"typedef int A[sizeof(Later)]; typedef int Later;", "Later", 6u,
                        undeclared_array_typedef_bound_name},
             std::tuple{"typedef int A[1 ? 4 : sizeof(Later)]; typedef int Later;", "Later", 10u,
                        undeclared_array_typedef_bound_name},
             std::tuple{"typedef int A[];", "[", 3u, expected_array_typedef_bound},
             std::tuple{"typedef float A[2];", "[", 3u, unsupported_array_typedef_element},
             std::tuple{"typedef int A[2][];", "[", 6u, expected_array_typedef_bound},
             std::tuple{"typedef int A[2], ;", ";", 7u, expected_typedef_name},
             std::tuple{"typedef int B, A[0];", "0", 6u, nonpositive_array_typedef_bound},
             std::tuple{"typedef int B, A[2][0];", "0", 9u, nonpositive_array_typedef_bound}}) {
      reject.operator()<c23::TranslationUnitProblem>(text, token, {}, [problem](auto actual) {
        return actual == problem;
      }, index);
    }
    reject.operator()<c23::TranslationUnitProblem>("typedef int A[2], B, A[3];", "A", 12, [](auto problem) {
      return problem == conflicting_typedef_type;
    }, 9);
    reject.operator()<c23::TranslationUnitProblem>(
        "typedef int A[2]; typedef int A[2u]; typedef int A[3];", "A", 12, [](auto problem) {
      return problem == conflicting_typedef_type;
    }, 16);
  }
  for (const std::string_view text : {"typedef int Row[2]; typedef Row Pair; typedef int Pair[3];",
                                      "typedef int Row[2]; typedef Row Pair; typedef const Row Pair;"}) {
    reject.operator()<c23::TranslationUnitProblem>(text, "Pair", text.find("Pair"), [](auto problem) {
      return problem == c23::TranslationUnitProblem::conflicting_typedef_type;
    });
  }
  reject.operator()<c23::TranslationUnitProblem>("typedef int (*View)[2]; typedef int (*View)[3];", "View", 14,
      [](auto error) { return error == c23::TranslationUnitProblem::conflicting_typedef_type; }, 14);
  reject.operator()<c23::IntReturnBodyError>(
      "int f(void) { const int m[2][3] = {}; return m[1][2] = 7; }", "=", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::invalid_assignment_target);
  }, 27);
  reject.operator()<c23::IntReturnBodyError>(
      "int write(int a[][3]); int f(void) { const int m[2][3] = {}; return write(m); }", "m", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::discarded_pointer_qualifiers);
  }, 34);
  reject.operator()<c23::IntReturnBodyError>(
      "int write(int a[][3]); int f(const int a[][3]) { return write(a); }", "a", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::discarded_pointer_qualifiers);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "void f(int a[const 2][3]) { a = 0; }", "a", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_while_assignment_target);
  }, 14);
  reject.operator()<c23::PrototypeError>("typedef int Row[3]; int f(int Row, Row other);", "Row", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_parameter_type;
  }, 13);
  reject.operator()<c23::FunctionDeclarationError>(
      "typedef int Row[3]; int f(const Row); int f(int *);", "f", 24, [](auto error) {
    return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
  }, 15);
  reject.operator()<c23::IntReturnBodyError>(
      "typedef int Row[3]; int f(const Row a) { a[0] = 4; return 0; }", "[", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unmodifiable_indexed_target);
  }, 16);
  reject.operator()<c23::TranslationUnitProblem>(
      "typedef int Row[3]; Row object(void);", "object", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::unsupported_declarator;
  }, 8);
  reject.operator()<c23::TranslationUnitProblem>("typedef int *A[2]; typedef int *const A[2];", "A", 13,
      [](auto problem) { return problem == c23::TranslationUnitProblem::conflicting_typedef_type; }, 12);
  for (const std::string_view text : {"typedef int (*const Method)(int); typedef int (*Method)(int);",
                                      "typedef int (*Method)(int); typedef int (*Method)(long);",
                                      "typedef int (*Method)(int); typedef long (*Method)(int);"}) {
    reject.operator()<c23::TranslationUnitProblem>(text, "Method", text.find("Method"), [](auto error) {
      return error == c23::TranslationUnitProblem::conflicting_typedef_type;
    });
  }
  // #3663. Parentheses are transparent only for a direct prototype.
  constexpr std::string_view grouped_conflict = "int (choose)(int); int (choose)(unsigned);";
  reject.operator()<c23::FunctionDeclarationError, true>(grouped_conflict, "choose", grouped_conflict.find("choose"),
      [](auto error) { return error.problem == c23::FunctionDeclarationProblem::incompatible_type; }, 10);
  constexpr std::string_view grouped_shadow = "typedef int Alias; int (Alias)(void);";
  reject.operator()<c23::TranslationUnitProblem, true>(grouped_shadow, "Alias", grouped_shadow.find("Alias"),
      [](auto problem) { return problem == c23::TranslationUnitProblem::ordinary_name_conflict; }, 6);
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int (f)(void) { return 1; }", "(", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_declarator;
      }, 1);
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int (f)(void) __attribute__((nothrow)) { return 1; }", "(", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_declarator;
      }, 1);
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int (*f)(void);", "(", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_declarator;
      }, 1);
  reject.operator()<c23::TranslationUnitProblem, true>(
      "int ((f))(void);", "(", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_declarator;
      }, 1);
  // #3662. Only a single pointer to an already visible named struct alias.
  reject.operator()<c23::FunctionDeclarationError, true>(
      "typedef struct Tag T; T *give(void) { return nullptr; }", "give", {}, [](auto error) {
        return error.problem == c23::FunctionDeclarationProblem::unsupported_type;
      });
  // #3818 admits declarations only. Keep aggregate calls and bodies gated.
  reject.operator()<c23::FunctionDeclarationError, true>(
      "typedef struct Tag T; T give(void) { return 0; }", "give", {}, [](auto error) {
        return error.problem == c23::FunctionDeclarationProblem::unsupported_type;
      });
  reject.operator()<c23::IntReturnBodyError, true>(
      "typedef struct Tag T; T give(void); int consumer(void) { return give(); }", "give", {}, [](auto error) {
        return has_return_problem(error, c23::DirectIntCallProblem::unsupported_prototype);
      });
  for (const std::string_view text : {
           "typedef struct { int n; } A; typedef struct { int n; } B; A give(void); B give(void);",
           "typedef struct Tag T; T give(void); T *give(void);"}) {
    reject.operator()<c23::FunctionDeclarationError, true>(text, "give", text.find("give"), [](auto error) {
      return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
    });
  }
  reject.operator()<c23::TranslationUnitProblem, true>(
      "typedef struct Tag T; T *object;", "object", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_record_use;
      }, 7);
  for (const auto& [text, token] : std::array{
           std::pair{"typedef struct Tag T; T **give(void);", "*"},
           std::pair{"typedef struct Tag T; T *const give(void);", "const"}}) {
    reject.operator()<c23::TranslationUnitProblem, true>(text, token, {}, [](auto problem) {
      return problem == c23::TranslationUnitProblem::unsupported_declarator;
    }, 7);
  }
  for (const std::string_view text : {
           "typedef struct A First; typedef struct B Second; First *give(void); Second *give(void);",
           "typedef struct A First; const First *give(void); volatile First *give(void);",
           "typedef struct A First; struct A *give(void); const First *give(void);",
           "typedef struct A First; typedef struct A *Handle; const First *give(void); Handle give(void);"}) {
    reject.operator()<c23::FunctionDeclarationError, true>(text, "give", text.find("give"), [](auto error) {
      return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
    });
  }
  // #3561. Keep the declaration-only boundary distinct from type conflicts.
  reject.operator()<c23::TranslationUnitProblem, true>(
      "typedef int NewTag; struct NewTag *lookup(void);", "NewTag", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unknown_return_struct_tag;
      }, 5);
  reject.operator()<c23::TranslationUnitProblem, true>(
      "struct A; struct A lookup(void);", "lookup", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_record_return_type;
      });
  reject.operator()<c23::TranslationUnitProblem, true>(
      "struct A; struct A *first(void), second(void);", "second", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_record_return_type;
      });
  reject.operator()<c23::TranslationUnitProblem, true>(
      "struct A; struct A **lookup(void);", "*", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_declarator;
      }, 6);
  reject.operator()<c23::TranslationUnitProblem, true>(
      "struct A; struct A *const lookup(void);", "const", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_declarator;
      });
  reject.operator()<c23::TranslationUnitProblem, true>(
      "struct A; struct A *handle;", "handle", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_record_use;
      });
  reject.operator()<c23::FunctionDeclarationError, true>(
      "struct A; struct A *lookup(void) { return nullptr; }", "lookup", {}, [](auto error) {
        return error.problem == c23::FunctionDeclarationProblem::unsupported_type;
      });
  for (const std::string_view text : {
           "struct A; struct B; struct A *lookup(void); struct B *lookup(void);",
           "struct A; struct A const *lookup(void); struct A *lookup(void);",
           "typedef struct A *Result; Result lookup(void); volatile struct A *lookup(void);"}) {
    reject.operator()<c23::FunctionDeclarationError, true>(text, "lookup", text.find("lookup"), [](auto error) {
      return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
    });
  }
  reject.operator()<c23::PrototypeError>(
      "int f(struct Late *value); struct Late { int value; };", "Late", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unknown_parameter_struct_tag;
      });
  reject.operator()<c23::PrototypeError>("struct Known; int f(struct Known value);", "value", 7, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_parameter_declarator;
  });
  reject.operator()<c23::PrototypeError>("struct Known; int f(struct Known **value);", "*", 7, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_parameter_declarator;
  });
  for (const auto& [text, token] : std::array{
           std::pair{"struct Known; int f(struct Known *v[2]);", "["},
           std::pair{"struct Known; int f(struct Known (*v));", "("}}) {
    reject.operator()<c23::PrototypeError>(text, token, 7, [](auto error) {
      return error.problem == c23::PrototypeProblem::unsupported_parameter_declarator;
    });
  }
  reject.operator()<c23::PrototypeError>(
      "struct Known; int f(struct Known *v, int a[sizeof((*v)+1)]);", "sizeof", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unsupported_array_bound;
      });
  const auto reject_forward = [&](std::string_view text, std::string_view site, auto expected) {
    const auto input = pp::preprocess(pointer_session, text, "/c23-unit/forward-error.c");
    const auto result = analyze(input.region, owner);
    const auto* error = result ? nullptr : std::get_if<c23::IntReturnBodyError>(&result.error().failure);
    check(input.diags.empty() && error && has_return_problem(*error, expected) &&
          result.error().at.item == item && input.region.site(result.error().at.offset).offset == text.rfind(site), text);
  };
  // #4462. N3096 §§6.5.2.3 and 6.5.16.1. A link may point at
  // an incomplete type, but a further selection needs its definition.
  reject_forward("struct Other; struct Link { struct Link *next; }; "
                 "void f(struct Link *p, struct Other *q) { p->next = q; }",
                 "q;", c23::IntExpressionProblem::unsupported_pointer_assignment);
  reject_forward("struct Link { struct Link *next; const struct Link *view; }; "
                 "void f(struct Link *p) { p->next = p->view; }",
                 "p->view", c23::IntExpressionProblem::unsupported_pointer_assignment);
  reject_forward("struct Other; struct Link { struct Other *next; }; "
                 "void f(struct Link *p) { p->next->missing = 0; }",
                 "->missing", c23::IntExpressionProblem::unsupported_member_assignment_base);
  reject_forward("struct Link { struct Link *volatile next; }; "
                 "void f(struct Link *p) { p->next = p; }",
                 "next =", c23::IntExpressionProblem::unsupported_assignment_member_type);
  {
    const auto links = [&](unsigned depth) {
      std::string text = "struct Link { struct Link *next; }; void update(struct Link *p) { p";
      for (unsigned i = 0; i < depth; ++i) text += "->next";
      return text + " = p; }";
    };
    const auto input = pp::preprocess(pointer_session, links(100), "/c23-unit/long-link.c");
    check(input.diags.empty() && analyze(input.region, owner).has_value(),
          "a long sequence of link selections within the depth budget accepts a self pointer");
    const auto text = links(140);
    const auto deep = pp::preprocess(pointer_session, text, "/c23-unit/deep-link.c");
    const auto failed = analyze(deep.region, owner);
    check(deep.diags.empty() && !failed && c23::describe(failed.error().failure).contains("nested too deeply") &&
          text.substr(deep.region.site(failed.error().at.offset).offset, 4) == "next",
          "reject excessive link depth at a selected name");
    constexpr auto stores = "struct Link { struct Link *next; }; "
                            "void clear(struct Link *p) { p->next = nullptr; p->next = 0; }";
    const auto nulls = pp::preprocess(pointer_session, stores, "/c23-unit/clear-link.c");
    check(nulls.diags.empty() && analyze(nulls.region, owner).has_value(), "both null constants clear a record link");
    // N3096 §6.3.2.3. All four are valid C. This slice supports the
    // null pointer constant but defers general void pointer conversions
    // and nested assignment expressions.
    for (const std::string_view rhs : {"(void *)0", "v", "(void *)v", "v = 0"}) {
      const auto source = std::format("struct Link {{ struct Link *next; }}; "
                                      "void f(struct Link *p, void *v) {{ p->next = {}; }}", rhs);
      const auto tokens = pp::preprocess(pointer_session, source, "/c23-unit/link-void.c");
      const auto result = analyze(tokens.region, owner);
      if (rhs == "(void *)0") {
        check(tokens.diags.empty() && result.has_value(), source);
      } else {
        check(tokens.diags.empty() && !result && result.error().at.item == item &&
              tokens.region.site(result.error().at.offset).offset == source.rfind(rhs), source);
      }
    }
  }
  reject_forward("struct A; struct B; void take(struct A *, struct B *); "
                 "void relay(struct A *slot) { take(slot, slot); }",
                 "slot", c23::DirectIntCallProblem::incompatible_address_argument);
  reject_forward("struct A; void take(struct A *); void relay(const struct A *slot) { take(slot); }",
                 "slot", c23::DirectIntCallProblem::discarded_pointer_qualifiers);
  reject_forward("typedef struct A Input; struct B; int take(struct B *); "
                 "int relay(Input *slot) { return take(slot); }",
                 "slot", c23::DirectIntCallProblem::incompatible_address_argument);
  reject_forward("typedef struct A Input; int take(struct A *); "
                 "int relay(const Input *slot) { return take(slot); }",
                 "slot", c23::DirectIntCallProblem::discarded_pointer_qualifiers);
  reject_forward("typedef struct First *FirstPtr; typedef struct Second *SecondPtr; "
                 "int take(FirstPtr); int relay(SecondPtr slot) { return take(slot); }",
                 "slot", c23::DirectIntCallProblem::incompatible_address_argument);
  reject_forward("typedef struct First *FirstPtr; int take(FirstPtr); "
                 "int relay(FirstPtr volatile slot) { return take(slot); }",
                 "FirstPtr", c23::IntReturnBodyProblem::unsupported_pointer_parameter);
  reject_forward("struct S; int f(struct S *) { return 0; }",
                 "struct S *", c23::IntReturnBodyProblem::unsupported_pointer_parameter);
  reject_forward("struct S; int take(struct S *); int f(const struct S *slot) { return take(slot); }",
                 "slot", c23::DirectIntCallProblem::discarded_pointer_qualifiers);
  reject_forward("struct S; int take(void *); int f(struct S *slot) { return take(slot); }",
                 "slot", c23::DirectIntCallProblem::unsupported_argument);
  for (const auto expression : {"slot == (7U)", "7U != slot"})
    reject_forward(std::format("typedef struct S View; int f(View *slot) {{ return {}; }}", expression),
                   "7U", c23::IntExpressionProblem::invalid_pointer_equality_operand);
  for (const auto body : {"return (slot + 1) == 0;", "return 0 == slot + 1;", "return 1 + slot == 0;",
                          "return sizeof(0 == (slot)[1]);", "return 0 == (slot)[1];",
                          "if (slot) return 1; return 0;", "return slot == other;"})
    reject_forward(std::format("typedef struct S View; int f(View *slot, void *other) {{ {} }}", body),
                   "slot", c23::IntExpressionProblem::unsupported_identifier_operand);
  reject_forward("struct S; int f(struct S *slot) { return *slot; }",
                 "slot", c23::IntReturnBodyProblem::unsupported_indirection);
  reject_forward("struct S; int f(struct S *slot) { return sizeof(slot + 1); }",
                 "slot", c23::IntExpressionProblem::unsupported_identifier_operand);
  for (const std::string_view text : {
           "struct A; struct B; int use(struct A *); int use(struct B *);",
           "struct A; int use(struct A *); int use(const struct A *);"}) {
    reject.operator()<c23::FunctionDeclarationError>(text, "use", text.find("use"), [](auto error) {
      return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
    });
  }
  reject.operator()<c23::PrototypeError, true>("int f(int *__restrict cell) { return *cell; }", "__restrict", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_restrict_parameter_definition;
  });
  reject.operator()<c23::PrototypeError, true>("int f(int *__restrict *cell);", "__restrict", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_parameter_restrict;
  });
  for (const auto text : {"int f(restrict int n);", "int f(int *restrict rows[2]);",
                          "typedef int *P; int f(restrict P p);", "typedef int *P; int f(P restrict p);",
                          "typedef int (*F)(int); int f(F restrict cb);"}) {
    reject.operator()<c23::PrototypeError, true>(text, "restrict", {}, [](auto error) {
      return error.problem == c23::PrototypeProblem::unsupported_parameter_restrict;
    });
  }
  reject.operator()<c23::PrototypeError, true>(
      "int f(int i, int *__restrict__ restrict cell) { return i; }", "__restrict__", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unsupported_restrict_parameter_definition;
      });
  reject.operator()<c23::FunctionDeclarationError, true>(
      "int f(const int *restrict p); int f(int *p);", "f", 4, [](auto error) {
        return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
      });
  reject.operator()<c23::PrototypeError, true>(
      "int f(int (*restrict p)[3]) { return 0; }", "restrict", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unsupported_restrict_parameter_definition;
      });
  reject.operator()<c23::PrototypeError, true>("int f(int (*restrict *p)[3]);", "restrict", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_parameter_restrict;
  });
  // #3544. Neither an extra pointer nor parameter array adjustment
  // may expose an unsupported record operand in an unevaluated bound.
  for (const auto parameter : {"P *pp", "P pp[]"}) {
    const auto text = std::format("typedef struct S *P; int reg({}, int a[sizeof((**pp)+1)]);", parameter);
    reject.operator()<c23::PrototypeError>(text, "sizeof", {}, [](auto error) {
      return error.problem == c23::PrototypeProblem::unsupported_array_bound;
    });
    const auto control = std::format("typedef int *P; int reg({}, int a[sizeof((**pp)+1)]);", parameter);
    const auto input = pp::preprocess(session, control, "/c23-unit/adjusted-pointer.c");
    check(input.diags.empty() && analyze(input.region, owner), control);
  }
  for (const auto text : {"typedef struct S *P; extern P slots[2];", "typedef struct S *P; extern P *slots[2];"}) {
    reject.operator()<c23::TranslationUnitProblem>(text, "[", {}, [](auto problem) {
      return problem == c23::TranslationUnitProblem::unsupported_declarator;
    });
  }
  reject.operator()<c23::TranslationUnitProblem>(
      "typedef int (*F)(int); extern F slots[2];", "[", {}, [](auto problem) {
        return problem == c23::TranslationUnitProblem::unsupported_declarator;
      });
  reject.operator()<c23::TranslationUnitProblem>("typedef void (**Method)(void);", "(", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::unsupported_typedef_declarator;
  }, 2);
  reject.operator()<c23::PrototypeError>(
      "typedef int (*Method)(int value, int value);", "value", 26, [](auto error) {
        return error.problem == c23::PrototypeProblem::repeated_parameter_name;
      });
  reject.operator()<c23::PrototypeError>(
      "typedef int Row[3]; typedef int (*Method)(int Row, Row other);", "Row", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unsupported_parameter_type;
      });
  reject.operator()<c23::PrototypeError>(
      "typedef int (*First)(int n); typedef int (*Second)(int values[n]);", "n", {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::unknown_array_bound_parameter;
      });
  reject.operator()<c23::FunctionDeclarationError>(
      "typedef int (*Method)(int); int callback_definition(Method method) { return 1; }",
      "callback_definition", {}, [](auto error) {
        return error.problem == c23::FunctionDeclarationProblem::unsupported_type;
      });
  reject.operator()<c23::IntReturnBodyError>(
      "typedef int (*F)(int); int receive(F); int f(void) { return receive(1); }", "1", {}, [](auto error) {
        return has_return_problem(error, c23::DirectIntCallProblem::nonzero_pointer_argument);
      });
  for (const auto text : {"typedef int (*Method)(int); typedef int (*Nested)(Method);",
                          "typedef int (*Method)(int); typedef Method (*Nested)(void);"}) {
    reject.operator()<c23::TranslationUnitProblem>(text, "Nested", {}, [](auto problem) {
      return problem == c23::TranslationUnitProblem::unsupported_typedef_declarator;
    });
  }
  reject.operator()<c23::TranslationUnitProblem>("int Clash(void); typedef int *Clash;", "Clash", 4, [](auto problem) {
    return problem == c23::TranslationUnitProblem::ordinary_name_conflict;
  }, 9);
  reject.operator()<c23::TranslationUnitProblem>("typedef int *P; typedef const int *P;", "P", 13, [](auto problem) {
    return problem == c23::TranslationUnitProblem::conflicting_typedef_type;
  }, 9);
  reject.operator()<c23::TranslationUnitProblem>("typedef int *const P; typedef int *P;", "P", 19, [](auto problem) {
    return problem == c23::TranslationUnitProblem::conflicting_typedef_type;
  }, 9);
  reject.operator()<c23::FunctionDeclarationError>(
      "typedef const int *P; int inspect(P); int inspect(int*);", "inspect", 26, [](auto problem) {
    return problem.problem == c23::FunctionDeclarationProblem::incompatible_type;
  }, 13);
  reject.operator()<c23::IntReturnBodyError>(
      "typedef int *P; int f(const P p) { p++; return 0; }", "p", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_for_step_target);
  }, 13);
  reject.operator()<c23::IntReturnBodyError>(
      "typedef const int *P; int f(P p) { p[0]=2; return 0; }", "[", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unmodifiable_indexed_target);
  }, 14);
  reject.operator()<c23::TranslationUnitProblem>("typedef int Alias, ;", ";", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::expected_typedef_name;
  }, 4);
  reject.operator()<c23::TranslationUnitProblem>("typedef int *P, *P, P;", "P", 13, [](auto problem) {
    return problem == c23::TranslationUnitProblem::conflicting_typedef_type;
  }, 8);
  reject.operator()<c23::TranslationUnitProblem>("int Clash; typedef int T, *Clash;", "Clash", 4, [](auto problem) {
    return problem == c23::TranslationUnitProblem::object_name_conflict;
  }, 8);
  reject.operator()<c23::PrototypeError>(
      "typedef int Alias; int f(int Alias, Alias other);", "Alias", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_parameter_type;
  }, 10);
  reject.operator()<c23::PrototypeError>("int f(Alias); typedef int Alias;", "Alias", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_parameter_type;
  }, 3);
  reject.operator()<c23::PrototypeError>("typedef const void Empty; int f(Empty);", "Empty", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::invalid_void_parameter;
  }, 8);
  using enum c23::IntReturnBodyProblem;
  reject.operator()<c23::IntReturnBodyError>(
      R"(int use(const unsigned char *); int f(void) { return use("Q"); })", R"("Q")", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::incompatible_address_argument);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "void use(unsigned char *); void f(int *p) { use(p); }", "p", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::incompatible_address_argument);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "void use(char *); void f(const char *p) { use(p); }", "p", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::discarded_pointer_qualifiers);
  });
  for (const auto text : {"int f(const char *p) { char *q = p; return 0; }",
                          "int f(int *p) { char *q = p; return 0; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "p", {}, [](auto error) {
      return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_local_initializer);
    });
  }
  for (const auto text : {"long f(int *p, char *q) { return p - q; }",
                          "long f(void *p, void *q) { return p - q; }", "long f(int *q) { return 1 - q; }",
                          "int f(void *q) { return 1 + *q; }", "int f(int q) { return 1 + *q; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "q", {}, [](auto error) {
      return has_return_problem(error, c23::IntExpressionProblem::unsupported_identifier_operand);
    });
  }
  for (const auto text : {"void f(const char *p) { p[1] = 'x'; }", "void f(const char *p) { p[1] += 1; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "[", {}, [](auto error) {
      return has_return_problem(error, c23::IntReturnBodyProblem::unmodifiable_indexed_target);
    });
  }
  for (const auto text : {"void f(void *p) { p += 1; }", "void f(const void *p) { p -= 1; }",
                          "void f(char *const p) { p += 1; }", "void f(const int *const p) { p -= 1; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "p", {}, [](auto error) {
      return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_while_assignment_target);
    });
  }
  // Floating calls and volatile parameter objects remain unsupported.
  reject.operator()<c23::IntReturnBodyError>("double f(void) { return 1; }", "{", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_function_type);
  });
  reject.operator()<c23::IntReturnBodyError>("int f(volatile unsigned char b) { return b; }", "volatile", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_parameter_type);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(void) { const unsigned char b=1; b=2; return b; }", "b", {}, [](auto error) {
    return has_return_problem(error, unsupported_while_assignment_target);
  }, 13);
  reject.operator()<c23::IntReturnBodyError>(
      "int f(void) { const short b=1; return b=2; }", "=", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::invalid_assignment_target);
  }, 14);
  reject.operator()<c23::IntReturnBodyError>(
      "int f(void) { const short b=1; b++; return b; }", "b", {}, [](auto error) {
    return has_return_problem(error, unsupported_for_step_target);
  }, 12);
  reject.operator()<c23::IntReturnBodyError>(
      "int f(volatile bool b) { return b; }", "volatile", {}, [](auto error) {
    return has_return_problem(error, unsupported_parameter_type);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(void) { unsigned volatile char b = 1; return b; }", "unsigned", {}, [](auto error) {
    return has_return_problem(error, unsupported_local_declarator);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(void) { unsigned char b = ; return 1; }", ";", {}, [](auto error) {
    return has_return_problem(error, missing_local_initializer);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(void) { { unsigned char b = 1; } return b; }", "b", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unresolved_identifier);
  });
  for (const auto text : {"int use(double); int f(void) { return use(7); }",
                          "double use(void); int f(void) { return use(); }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "use", {}, [](auto error) {
      return has_return_problem(error, c23::DirectIntCallProblem::unsupported_prototype);
    });
  }
  for (const auto text : {"void f(const unsigned char *p) { p[1] = 1; }", "void f(const unsigned char *p) { p[1]++; }",
                          "void f(void) { const int a[] = {1}; a[0] = 2; }",
                          "void f(void) { const short a[] = {1}; a[0] = 2; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "[", {}, [](auto error) {
      return has_return_problem(error, c23::IntReturnBodyProblem::unmodifiable_indexed_target);
    });
  }
  reject.operator()<c23::IntReturnBodyError>(
      "void use(unsigned char *); void f(void) { const unsigned char a[] = {1}; use(a); }", "a", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::discarded_pointer_qualifiers);
  });
  struct BadArray {
    std::string_view declaration;
    std::string_view token;
    c23::IntReturnBodyProblem problem;
  };
  for (const auto& [declaration, token, problem] : std::array{
           BadArray{R"(char a[1] = "ab";)", R"("ab")", unsupported_local_initializer},
           BadArray{R"(signed char a[1] = "ab";)", R"("ab")", unsupported_local_initializer},
           BadArray{R"(unsigned char a[2] = {"a\0b"};)", R"("a\0b")", unsupported_local_initializer},
           BadArray{R"(unsigned short a[] = "ab";)", R"("ab")", unsupported_local_initializer},
           BadArray{R"(signed char a[] = L"ab";)", R"(L"ab")", unsupported_local_initializer},
           BadArray{R"(static unsigned char a[1] = "ab";)", R"("ab")", unsupported_local_initializer},
           BadArray{"char *a = a;", "a", self_initializer},
           BadArray{"int *p = &p[0];", "p", self_initializer},
           BadArray{"int *p = &(p)[0];", "p", self_initializer},
           BadArray{"char *a = ;", ";", missing_local_initializer},
           BadArray{"int a[0] = {};", "0", unsupported_local_declarator},
           BadArray{"int a[4097] = {};", "4097", unsupported_local_declarator},
           BadArray{"int a[4095] = {}, b[2] = {};", "2", unsupported_local_declarator},
           BadArray{"int a[2 = {1};", "=", unsupported_local_declarator},
           BadArray{"int a[];", ";", missing_local_initializer},
           BadArray{"int a[], b;", ",", missing_local_initializer},
           BadArray{"int a[4095], b[2];", "2", unsupported_local_declarator},
           BadArray{"volatile short a[1] = {1};", "volatile", unsupported_statement},
           BadArray{"short volatile a[1] = {1};", "[", unsupported_local_declarator},
           BadArray{"int n = 2; long a[n];", "n", unsupported_local_declarator},
           BadArray{"int a[] = {};", "}", unsupported_local_initializer},
           BadArray{"int a[1] = {1, 2};", "2", excess_local_array_initializer_elements},
           BadArray{"int a[] = {a};", "a", self_initializer}}) {
    reject.operator()<c23::IntReturnBodyError>(std::format("int f(void) {{ {} return 0; }}", declaration), token, {},
        [&](auto error) { return has_return_problem(error, problem); });
  }
  reject.operator()<c23::IntReturnBodyError>(
      "int consume(int *); int f(void) { int values[] = {1}; return consume(&values); }", "&", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::incompatible_address_argument);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int take(void *); int f(void) { const int a[3] = {}; return take(&a); }", "&", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::discarded_pointer_qualifiers);
  });
  for (const auto source : {
           "int take(void *); int f(int n) { int a[3]; const int b[3] = {}; return take(n ? &a : &b); }",
           "int take(void *); int f(int n) { int a[3]; const int b[3] = {}; return take(n ? &b : &a); }"}) {
    reject.operator()<c23::IntReturnBodyError>(source, "n", {}, [](auto error) {
      return has_return_problem(error, c23::DirectIntCallProblem::discarded_pointer_qualifiers);
    });
  }
  reject.operator()<c23::IntReturnBodyError>(
      "int f(int n) { int a[2], b[3]; return (n ? &a : &b) != 0; }", "?", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::invalid_pointer_conditional);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int consume(int *); int f(void) { int values[] = {1}; return consume(values + values); }",
      "values", {}, [](auto error) {
    return error.token == 27 && has_return_problem(error, c23::DirectIntCallProblem::unsupported_argument);
  });
  for (const auto text : {"int object, f(void) { return 0; }", "int f(void), *g(void) { return nullptr; }"}) {
    reject.operator()<c23::TranslationUnitProblem>(text, "{", {}, [](auto problem) {
      return problem == c23::TranslationUnitProblem::unsupported_declarator;
    });
  }
  for (const auto text : {"int f(void), f;", "int f, f(void);"}) {
    reject.operator()<c23::TranslationUnitProblem>(text, "f", 4, [](auto problem) {
      return problem == c23::TranslationUnitProblem::object_name_conflict;
    });
  }
  reject.operator()<c23::PrototypeError>("int f(int n), g(int a[n]);", "n", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unknown_array_bound_parameter && error.token == 12;
  }, 12);
  reject.operator()<c23::FunctionDeclarationError>("int f(void), *f(void);", "f", 4, [](auto error) {
    return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
  }, 7);
  reject.operator()<c23::FunctionDeclarationError>("int f(void); long f(void);", "f", 4, [](auto error) {
    return error.problem == c23::FunctionDeclarationProblem::incompatible_type &&
           error.declaration.at.offset == 7;
  });
  reject.operator()<c23::PrototypeError>("int q(int values[count], int count);", "count", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unknown_array_bound_parameter && error.token == 6;
  });
  reject.operator()<c23::PrototypeError>("int before(int count); int after(int values[count]);", "count", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unknown_array_bound_parameter && error.token == 13;
  });
  reject.operator()<c23::PrototypeError>("int q(int n, int values[n + 1]);", "+", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_array_bound;
  });
  // Valid variably modified bounds remain outside the fixed-expression subset.
  reject.operator()<c23::PrototypeError>("int f(int n, int a[1+n]) { return 0; }", "1", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_array_bound && error.token == 9;
  }, 9);
  reject.operator()<c23::PrototypeError>("int q(int values[2 + ]);", "2", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_array_bound && error.token == 6;
  }, 6);
  reject.operator()<c23::PrototypeError>("typedef char T; int f(int a[sizeof(T) - 1]);", "sizeof", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::invalid_array_bound && error.token == 10;
  }, 10);
  for (const auto& [bound, first] : std::array{std::pair{"1 - 1", "1"}, std::pair{"-1", "-"}}) {
    for (const auto ending : {";", " { return 0; }"}) {
      const auto text = std::format("int q(int values[const {}]){}", bound, ending);
      reject.operator()<c23::PrototypeError>(text, first, {}, [](auto error) {
        return error.problem == c23::PrototypeProblem::invalid_array_bound && error.token == 7;
      }, 7);
    }
  }
  for (const auto text : {"int q(int values[0]);", "int q(int values[0]) { return 0; }"}) {
    reject.operator()<c23::PrototypeError>(text, "0", {}, [](auto error) {
      return error.problem == c23::PrototypeProblem::invalid_array_bound && error.token == 6;
    }, 6);
  }
  for (const auto text : {"int q(int values[const const 0]);", "int q(int values[const const 0]) { return 0; }"}) {
    reject.operator()<c23::PrototypeError>(text, "0", {}, [](auto error) {
      return error.problem == c23::PrototypeProblem::invalid_array_bound && error.token == 8;
    }, 8);
  }
  reject.operator()<c23::PrototypeError>("int q(int a[const const *]) { return 0; }", "*", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::star_array_parameter_definition;
  }, 8);
  reject.operator()<c23::PrototypeError>("int q(int n, int a[const n]) { return 0; }", "[", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_array_parameter_definition;
  }, 8);
  reject.operator()<c23::PrototypeError>("int q(int a[const missing]);", "missing", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unknown_array_bound_parameter;
  }, 7);
  reject.operator()<c23::IntReturnBodyError>("void f(int a[static const 2]) { a = 0; }", "a", {}, [](auto error) {
    return has_return_problem(error, unsupported_while_assignment_target);
  }, 12);
  reject.operator()<c23::IntReturnBodyError>("void f(const int a[const static 2]) { a[0] = 1; }", "[", {}, [](auto error) {
    return has_return_problem(error, unmodifiable_indexed_target);
  }, 14);
  reject.operator()<c23::IntReturnBodyError>("void f(int a[const 2]) { a = 0; }", "a", {}, [](auto error) {
    return has_return_problem(error, unsupported_while_assignment_target);
  }, 11);
  reject.operator()<c23::IntReturnBodyError>("void f(int a[const]) { ++a; }", "a", {}, [](auto error) {
    return has_return_problem(error, unsupported_for_step_target);
  }, 11);
  reject.operator()<c23::IntReturnBodyError>("void f(const int a[const 2]) { a[0] = 1; }", "[", {}, [](auto error) {
    return has_return_problem(error, unmodifiable_indexed_target);
  }, 13);
  reject.operator()<c23::PrototypeError>("int q(int n, int values[n]) { return 0; }", "[", {}, [](auto error) {
    return error.problem == c23::PrototypeProblem::unsupported_array_parameter_definition;
  });
  reject.operator()<c23::FunctionDeclarationError>("int q(const int a[]); int q(int*);", "q", 4, [](auto error) {
    return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
  });
  reject.operator()<c23::FunctionDeclarationError>(
      "int q(const char **); int q(char *a[]) { return 0; }", "q", 4, [](auto error) {
    return error.problem == c23::FunctionDeclarationProblem::incompatible_type;
  });
  reject.operator()<c23::FunctionDeclarationError>(
      "int f(void) { return 1; }\nint f(void) { return 2; }", "f", 4, [](auto error) {
    return error.problem == c23::FunctionDeclarationProblem::duplicate_definition &&
           error.declaration.at.offset == 11;
  });
  reject.operator()<c23::PrototypeError>("int f(int x, int x);", "x", 10, [](auto error) {
    return error.problem == c23::PrototypeProblem::repeated_parameter_name;
  });
  // Mixed linkage is outside the supported subset (N3096 §6.2.2/7).
  for (const std::string_view text : {"extern int value; static int value;",
                                      "void f(void) { extern int value; } static int value;",
                                      "int value; static int value = 1;",
                                      "extern void *value; static void *value;",
                                      "static int value; extern int value; int value;",
                                      "static int value = 1; int value = 2;"}) {
    reject.operator()<c23::TranslationUnitProblem>(text, "value", text.find("value"), [](auto problem) {
      return problem == c23::TranslationUnitProblem::unsupported_mixed_object_linkage;
    });
  }
  reject.operator()<c23::TranslationUnitProblem>(
      "static long value; extern unsigned long value;", "value", 12, [](auto problem) {
    return problem == c23::TranslationUnitProblem::incompatible_object_type;
  });
  // A block-only declaration cannot supply a visible bound at file scope.
  reject.operator()<c23::TranslationUnitProblem>("void f(void) { extern int a[2]; } int a[];", "[", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::unsupported_declarator;
  }, 16);
  for (const std::string_view text : {"int *value; extern const int *value;",
                                      "void f(void) { extern int *value; } const int *value;",
                                      "void f(void) { extern int value[2]; } int value[3];",
                                      "int *const value; extern int *value;",
                                      "int **value; extern int *const *value;",
                                      "typedef int *P; P value; void *value;",
                                      "int value, *value;", "int *value, value[2];"}) {
    reject.operator()<c23::TranslationUnitProblem>(text, "value", text.find("value"), [](auto problem) {
      return problem == c23::TranslationUnitProblem::incompatible_object_type;
    });
  }
  for (const auto text : {"int value,;", "int value = 2,;", "int value[2],;", "int f(void),;"}) {
    reject.operator()<c23::TranslationUnitProblem>(text, ";", {}, [](auto problem) {
      return problem == c23::TranslationUnitProblem::expected_object_declarator;
    });
  }
  for (const auto& [text, token] : std::array{
           std::pair{std::string_view{"int first, item, item[2];"}, 5u},
           std::pair{std::string_view{"int first, item[3], item[2];"}, 8u}}) {
    reject.operator()<c23::TranslationUnitProblem>(text, "item", text.find("item"), [](auto problem) {
      return problem == c23::TranslationUnitProblem::incompatible_object_type;
    }, token);
  }
  constexpr std::string_view repeated = "int item, item = 3, item = 4;";
  reject.operator()<c23::TranslationUnitProblem>(repeated, "item", repeated.find("item = 3"), [](auto problem) {
    return problem == c23::TranslationUnitProblem::duplicate_initialized_object;
  }, 7);
  constexpr std::string_view duplicate_init = "static int value; extern int value = 2; static int value = 3;";
  reject.operator()<c23::TranslationUnitProblem>(
      duplicate_init, "value", duplicate_init.find("value = 2"), [](auto problem) {
    return problem == c23::TranslationUnitProblem::duplicate_initialized_object;
  });
  for (const auto& [text, token, index] : std::array{
           std::tuple{"static const unsigned short a[2]; unsigned short *p = a;", "a", 14u},
           std::tuple{"int a[2]; short *p = a;", "a", 10u},
           std::tuple{"int a[2], *p = a, *q = p;", "p", 14u},
           std::tuple{"int n; short *p = &n;", "&", 7u},
           std::tuple{"int *const p; int **q = &p;", "&", 10u},
           std::tuple{"int *p; const int **q = &p;", "&", 10u},
           std::tuple{"const int n = 3; int *p = &n;", "&", 10u},
           std::tuple{"int *p = &missing;", "missing", 5u},
           std::tuple{"int *p = &later; int later;", "later", 5u}}) {
    reject.operator()<c23::TranslationUnitProblem>(text, token, {}, [](auto problem) {
      return problem == c23::TranslationUnitProblem::unsupported_object_initializer;
    }, index);
  }
  reject.operator()<c23::TranslationUnitProblem>(
      "int *target; int *p = (target = nullptr);", "(", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::unsupported_object_initializer;
  }, 8);
  reject.operator()<c23::TranslationUnitProblem>(
      "int *target = nullptr; int *p = target;", "target", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::unsupported_object_initializer;
  }, 10);
  reject.operator()<c23::TranslationUnitProblem>("int n; int *p = n;", "n", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::unsupported_object_initializer;
  }, 7);
  for (const auto& [text, token] : std::array{
           std::pair{"int value = {3, 42};", "42"},
           std::pair{"int *object = 7;", "7"},
           std::pair{"int scalar, *object = {7};", "7"},
           std::pair{"int *object = (char *)0;", "("},
           std::pair{"int n; static unsigned char *p = (unsigned char *)&n;", "("},
           std::pair{"int *object = (const void *)0;", "("},
           std::pair{"int value = 3.5;", "3.5"},
           std::pair{"int get(void); int value = get();", "get"},
           std::pair{"int value = 2, other = 3.5;", "3.5"}}) {
    reject.operator()<c23::TranslationUnitProblem>(text, token, {}, [](auto problem) {
      return problem == c23::TranslationUnitProblem::unsupported_object_initializer;
    });
  }
  for (const auto& [text, token] : std::array{
           std::pair{"int value = ;", ";"},
           std::pair{"int *object = missing;", "missing"},
           std::pair{"const int limit = 3; int value = limit;", "limit"},
           std::pair{"int value = 1 || missing;", "missing"}}) {
    reject.operator()<c23::TranslationUnitProblem>(text, token, {}, [](auto problem) {
      return problem == c23::TranslationUnitProblem::invalid_object_initializer;
    });
  }
  reject.operator()<c23::TranslationUnitProblem>("volatile short value;", ";", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::unsupported_declarator;
  });
  reject.operator()<c23::IntReturnBodyError>(
      "const int value = 3; int f(void) { return value = 2; }", "=", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::invalid_assignment_target);
  }, 14);
  reject.operator()<c23::IntReturnBodyError>(
      "static const int value = 3; void f(void) { value += 1; }", "value", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_while_assignment_target);
  }, 13);
  reject.operator()<c23::TranslationUnitProblem>("float value;", ";", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::unsupported_declarator;
  });
  reject.operator()<c23::TranslationUnitProblem>("inline int f(void) { return 1; }", "inline", {}, [](auto problem) {
    return problem == c23::TranslationUnitProblem::unsupported_external_inline;
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(void) { return later(4,7); } extern int later(int,int);", "later", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unresolved_function);
  });
  {
    constexpr std::string_view text = "int f(int x) { if (x ? 1 : 0) return 7; return 11; }";
    const auto input = pp::preprocess(session, text, "/c23-unit/conditional.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
  }
  reject.operator()<c23::IntReturnBodyError>(
      "int f(int x) { if (x ? 1) return 7; return 11; }", ")", {}, [](auto error) {
    return error.token == 12 && has_return_problem(error, c23::IntExpressionProblem::expected_conditional_colon);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int read(int); int f(void) { return sizeof read(); }", ")", {}, [](auto error) {
    return error.token == 16 && has_return_problem(error, c23::DirectIntCallProblem::wrong_argument_count);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(int,int); int g(int); int m(void) { return f(4,g()); }", ")", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::wrong_argument_count);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "extern int f(float); int m(void) { return f(4); }", "f", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unsupported_prototype);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "extern int f(int); int m(void) { return f(4.0); }", "4.0", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unsupported_argument);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(int *); int f(unsigned int n) { return g(&n); }", "&", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::incompatible_address_argument);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(const int **); int f(int **p) { return g(p); }", "p", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::incompatible_address_argument);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(int **); int f(int *const *p) { return g(p); }", "p", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::discarded_pointer_qualifiers);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(int *); int f(int *p) { return g(&p); }", "&", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::incompatible_address_argument);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(double *); int f(void) { int n = 3; return g(&n); }", "g", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unsupported_prototype);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(int *, int); int f(void) { int n = 3; const int m = 4; return g(&n, ++m); }", "++", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::invalid_update_target);
  });
  // N3096 §§6.3.2.1, 6.7.6.3, 6.7.8. Top-level const belongs to
  // the parameter object, not the function type or the value read from it.
  for (const auto text : {"int f(int); int f(const int selected) { return selected; }",
                          "typedef const int Alias; int f(int); int f(Alias selected) { return selected; }",
                          "typedef int Alias; int f(int); int f(Alias const selected) { return selected; }"}) {
    const auto input = pp::preprocess(session, text, "/c23-unit/const-parameter.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (!tu || tu->size() != 2 || !tu->back().definition) continue;
    const auto& definition = *tu->back().definition;
    const auto slots = in.seqs.elements(definition.body.locals);
    const auto qualified = ast::with_cv(int_type, ast::Cv::const_);
    const auto read = in.ast.get<ast::ImplicitConversion>(returned_expression(in, definition));
    const auto ref = in.ast.get<ast::LocalRef>(read.operand.id);
    check(tu->front().declaration.type == tu->back().declaration.type &&
          slots.size() == 1 && slots[0].type == qualified && ref.local == 0 &&
          ref.info.type == qualified && ref.info.category == ast::ValueCategory::lvalue &&
          read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
          read.info.type == int_type && read.info.category == ast::ValueCategory::prvalue, text);
  }
  reject.operator()<c23::IntReturnBodyError>("int f(const int x) { x=1; return x; }", "x", {}, [](auto error) {
    return has_return_problem(error, unsupported_while_assignment_target);
  }, 8);
  reject.operator()<c23::IntReturnBodyError>(
      "typedef const int Alias; int f(Alias x) { x+=1; return x; }", "x", {}, [](auto error) {
    return has_return_problem(error, unsupported_while_assignment_target);
  }, 12);
  reject.operator()<c23::IntReturnBodyError>(
      "typedef const int Alias; int f(Alias x) { ++x; return x; }", "x", {}, [](auto error) {
    return has_return_problem(error, unsupported_for_step_target);
  }, 13);
  reject.operator()<c23::IntReturnBodyError>("int f(const int x) { x--; return x; }", "x", {}, [](auto error) {
    return has_return_problem(error, unsupported_for_step_target);
  }, 8);
  reject.operator()<c23::IntReturnBodyError>(
      "int g(int *); int f(const int x) { return g(&x); }", "&", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::discarded_pointer_qualifiers);
  }, 18);
  reject.operator()<c23::IntReturnBodyError>("int f(volatile int x) { return x; }", "volatile", {}, [](auto error) {
    return has_return_problem(error, unsupported_parameter_type);
  }, 3);
  reject.operator()<c23::IntReturnBodyError>(
      "typedef volatile int Alias; int f(Alias x) { return x; }", "Alias", {}, [](auto error) {
    return has_return_problem(error, unsupported_parameter_type);
  }, 8);
  reject.operator()<c23::IntReturnBodyError>(
      "typedef const int Alias; int f(volatile Alias x) { return x; }", "volatile", {}, [](auto error) {
    return has_return_problem(error, unsupported_parameter_type);
  }, 8);
  // N3096 §6.9.1. An unnamed parameter occupies its argument slot
  // without introducing an identifier into the function body.
  for (const auto& [text, type] : std::array{
           std::pair{"int f(int) { return 1; }", int_type},
           std::pair{"int f(int *) { return 0; }", ast::pointer_to(in, int_type)}}) {
    const auto input = pp::preprocess(session, text, "/c23-unit/unnamed.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 1 && tu->front().definition, text);
    if (!tu || tu->size() != 1 || !tu->front().definition) continue;
    const auto slots = in.seqs.elements(tu->front().definition->body.locals);
    const auto params = in.seqs.elements(tu->front().declaration.params);
    check(slots.size() == 1 && params.size() == 1 && slots[0].type == type && params[0].type == type &&
          slots[0].flags == sema::local_flag::parameter && slots[0].name == params[0].name &&
          in.names.spelling(slots[0].name).empty(), text);
  }
  {
    constexpr auto text = "int f(int prior, int *base, int arg); "
                          "int f(const int, int [], int selected) { int prior = 2; return selected + prior; }";
    const auto input = pp::preprocess(session, text, "/c23-unit/unnamed-slots.c");
    const auto tu = analyze(input.region, owner);
    check(input.diags.empty() && tu && tu->size() == 2 && tu->back().definition, text);
    if (tu && tu->size() == 2 && tu->back().definition) {
      const auto& definition = *tu->back().definition;
      const auto slots = in.seqs.elements(definition.body.locals);
      check(tu->front().declaration.type == tu->back().declaration.type && slots.size() == 4 &&
            slots[0].type == ast::with_cv(int_type, ast::Cv::const_) && slots[1].type == ast::pointer_to(in, int_type) &&
            slots[0].flags == sema::local_flag::parameter && slots[1].flags == sema::local_flag::parameter &&
            slots[2].flags == sema::local_flag::parameter && in.names.spelling(slots[0].name).empty() &&
            in.names.spelling(slots[1].name).empty() && in.names.spelling(slots[2].name) == "selected" &&
            in.names.spelling(slots[3].name) == "prior", text);
      const auto add = in.ast.get<ast::Binary>(returned_expression(in, definition));
      const auto lhs = in.ast.get<ast::ImplicitConversion>(add.lhs.id);
      const auto rhs = in.ast.get<ast::ImplicitConversion>(add.rhs.id);
      check(in.ast.get<ast::LocalRef>(lhs.operand.id).local == 2 &&
            in.ast.get<ast::LocalRef>(rhs.operand.id).local == 3, text);
    }
  }
  reject.operator()<c23::IntReturnBodyError>(
      "int f(int prior); int f(int) { return prior; }", "prior", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unresolved_identifier);
  }, 14);
  reject.operator()<c23::IntReturnBodyError>("int f(volatile int) { return 1; }", "volatile", {}, [](auto error) {
    return has_return_problem(error, unsupported_parameter_type);
  }, 3);
  reject.operator()<c23::IntReturnBodyError>("int f(int *p) { return (int)p; }", "p", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unsupported_body_int_cast_type);
  }, 12);
  for (const auto text : {"int f(int *p) { return 2 * p; }", "int f(int *p) { return p << 2; }",
                          "int f(int *p) { return 2 >> p; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "p", {}, [](auto error) {
      return has_return_problem(error, c23::IntExpressionProblem::unsupported_identifier_operand);
    });
  }
  reject.operator()<c23::IntReturnBodyError>("int f(int *p) { int n = p; return n; }", "p", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_local_initializer);
  });
  reject.operator()<c23::IntReturnBodyError>("int g(int); int f(int *p) { return g(p); }", "p", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unsupported_argument);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(int *p) { if (p) { int *p = !p; } return 0; }", "p", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::self_initializer);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int present(int *); int f(void) { int x = present(&x) + x; return 0; }", "x", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::self_initializer);
  }, 22);
  // A scalar truth context does not relax the operand rules for other operators.
  for (const auto text : {"int f(int *p) { switch (p) { default: return 1; } return 0; }",
                          "int f(int *p) { if (~p) return 1; return 0; }",
                          "int f(int *p) { return !+p; }", "int f(int *p) { return p && (1 | p); }",
                          "int f(int *p) { return p || (1 % p); }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "p", {}, [](auto error) {
      return has_return_problem(error, c23::IntExpressionProblem::unsupported_identifier_operand);
    });
  }
  for (const auto text : {"int f(int *p) { return p ? p : 1; }", "int f(int *p) { return p ? 2 : p; }",
                          "int *f(int *p, int n) { return p ? n : p; }",
                          "int *f(int *p, unsigned int *q) { return 1 ? p : q; }",
                          "int *f(int *p, const char *q) { return 0 ? q : p; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "?", {}, [](auto error) {
      return has_return_problem(error, c23::IntExpressionProblem::invalid_pointer_conditional) &&
             c23::describe(error) == "C conditional requires compatible pointers, an object and void pointer pair, "
                                     "or a pointer and a null pointer constant";
    });
  }
  reject.operator()<c23::IntReturnBodyError>("int f(volatile int *) { return 0; }", "volatile", {}, [](auto error) {
    return has_return_problem(error, unsupported_pointer_parameter);
  }, 3);
  reject.operator()<c23::IntReturnBodyError>("int f(int n) { return *n; }", "*", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::indirection_requires_pointer) &&
           c23::describe(error) == "C indirection requires a pointer operand";
  });
  reject.operator()<c23::IntReturnBodyError>("int f(int *p) { return *; }", ";", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::missing_indirection_operand);
  });
  reject.operator()<c23::IntReturnBodyError>("int f(int *const p) { return *p++; }", "++", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::invalid_update_target);
  });
  reject.operator()<c23::IntReturnBodyError>("void f(int n) { n += *; }", ";", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::expected_expression);
  });
  reject.operator()<c23::IntReturnBodyError>("int f(int *p) { return *missing; }", "missing", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unresolved_identifier);
  });
  reject.operator()<c23::IntReturnBodyError>("int f(volatile int *p) { return *p; }", "volatile", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_pointer_parameter);
  });
  reject.operator()<c23::IntReturnBodyError>("int f(int *volatile p) { return *p; }", "int", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_pointer_parameter);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(int selected) { return selected + (unknown * 2); }", "unknown", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unresolved_identifier);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(void); int f(int x) { return x + g; }", "g", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unsupported_identifier_operand);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(void); int f(int g) { return 1 + g(); }", "g", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unsupported_designator);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(int); int f(int x) { return g(x + 1,); }", ")", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::expected_argument);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(void) { if (g()) return 7; return 11; } int g(void);", "g", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unresolved_function);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(int n) { while (n) n = absent(n); return n; }", "absent", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unresolved_function);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(void); int f(long n) { while (n) { n = 0; g = 1; } return n; }", "g", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_while_assignment_target);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(long n) { while (n) { n = 0; n = unknown; } return n; }", "unknown", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unresolved_identifier);
  });
  for (const auto& [text, op] : std::array{
           std::pair{"void f(int *p) { p *= 2; }", "*="},
           std::pair{"void f(int *p) { p <<= 2; }", "<<="},
           std::pair{"void f(int *p, int *q) { p += q; }", "+="},
           std::pair{"int f(int *p, int *q) { return *(p -= q); }", "-="}}) {
    reject.operator()<c23::IntReturnBodyError>(text, op, {}, [](auto error) {
      return has_return_problem(error, c23::IntExpressionProblem::invalid_pointer_compound);
    });
  }
  reject.operator()<c23::IntReturnBodyError>("void f(int n, int *p) { n %= p; }", "p", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unsupported_identifier_operand);
  });
  reject.operator()<c23::IntReturnBodyError>("void f(int n) { n /= 1.0; }", "1.0", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_compound_assignment_operand);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int f(int *const p) { while (0) p = 0; return 1; }", "p", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_while_assignment_target);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(int); int f(int x) { if (x) return g(missing); return 11; }", "missing", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unsupported_argument);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(int); int f(void) { return g(missing()); }", "missing", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unresolved_function);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(int); int f(void) { int g = 1; if (g(2)) return 1; return 0; }", "g", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unsupported_designator);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(int *); int f(long n) { return 1 + g(&n); }", "&", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::incompatible_address_argument);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int g(int, ...); int f(void) { return 1 + g(2, 3); }", "g", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unsupported_prototype);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int pick(void); int f(int pick) { return pick(); }", "pick", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unsupported_designator);
  });
  for (const auto text : {"int f(void) { int x = {1, 42}; return 0; }",
                          "int f(void) { int *p = {0, 42}; return 0; }",
                          "int f(void) { static int x = {1, 42}; return 0; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "42", {}, [](auto error) {
      return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_local_initializer);
    });
  }
  for (const auto& [text, token] : std::array{
           std::pair{"int next(void); int f(void) { static int n=next(); return n; }", "next"},
           std::pair{"int f(int seed) { static int n=seed; return n; }", "seed"},
           std::pair{"void f(int seed) { static int *p = seed; }", "seed"},
           std::pair{"void f(int *q) { static int *p = {q}; }", "q"},
           std::pair{"int f(int seed) { static int n={seed,}; return n; }", "seed"},
           std::pair{"int f(void) { static int n=0 ? 1 : 7/0; return n; }", "7"}}) {
    reject.operator()<c23::IntReturnBodyError>(text, token, {}, [](auto error) {
      return has_return_problem(error, c23::IntReturnBodyProblem::nonconstant_static_initializer);
    });
  }
  for (const auto& [text, token, index] : std::array{
           std::tuple{"void f(void) { static int *p = 7; }", "7", 11u},
           std::tuple{"void f(void) { static int *p = {7}; }", "7", 12u},
           std::tuple{"void f(void) { static int *p = (char *)0; }", "(", 11u},
           std::tuple{"typedef int *P; void f(void) { static P p = (const void *)0; }", "(", 15u}}) {
    reject.operator()<c23::IntReturnBodyError>(text, token, {}, [](auto error) {
      return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_local_initializer);
    }, index);
  }
  reject.operator()<c23::IntReturnBodyError>(
      "void f(int seed) { for (static int n=seed; n; --n) ; }", "seed", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::nonconstant_static_initializer);
  }, 13);
  reject.operator()<c23::IntReturnBodyError>(
      "void f(void) { for (typedef int T = 1; ; ) break; }", "=", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_local_declarator);
  });
  for (const auto& [text, index] : std::array{
           std::pair{"int f(void) { for (static int n=0; n; --n) ; return n; }", 21u},
           std::pair{"int f(void) { for (typedef int n; ; ) break; return sizeof(n); }", 19u}}) {
    reject.operator()<c23::IntReturnBodyError>(text, "n", {}, [](auto error) {
      return has_return_problem(error, c23::IntExpressionProblem::unresolved_identifier);
    }, index);
  }
  reject.operator()<c23::IntReturnBodyError>("void f(void) { int n; static int n; }", "n", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::duplicate_local_name);
  }, 11);
  reject.operator()<c23::IntReturnBodyError>("void f(void) { static const int n=3; n++; }", "n", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_for_step_target);
  }, 13);
  reject.operator()<c23::IntReturnBodyError>(
      "int f(int input) { int input = 7; return input; }", "input", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::duplicate_local_name);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int target(void); int f(void) { int target = 7; return target(); }", "target", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::unsupported_designator);
  });
  reject.operator()<c23::IntReturnBodyError>(
      "int target(void); int f(void) { int target = target; return 1; }", "target", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::self_initializer);
  });
  for (const auto text : {"void f(void *p) { for (; 0; p++) {} }", "void f(const void *p) { --p; }",
                          "void f(int *const p) { ++p; }", "void f(const unsigned char *const p) { p--; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "p", {}, [](auto error) {
      return has_return_problem(error, c23::IntReturnBodyProblem::unsupported_for_step_target);
    });
  }
  for (const auto text : {"void f(const int *p) { p[0] = 1; }", "void f(const unsigned int *p) { ++p[0]; }",
                          "void f(const int *p) { 0[p]--; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "[", {}, [](auto error) {
      return has_return_problem(error, c23::IntReturnBodyProblem::unmodifiable_indexed_target);
    });
  }
  reject.operator()<c23::IntReturnBodyError>(
      R"(void use(char *); void f(void) { unsigned char a[] = "x"; use(a); })", "a", {}, [](auto error) {
    return has_return_problem(error, c23::DirectIntCallProblem::incompatible_address_argument);
  });
  for (const auto text : {"void use(unsigned int *); void f(int *p) { use(p); }",
                          "void use(int *); void f(unsigned int *p) { use(p); }",
                          "void use(int *); void f(void) { unsigned int p[] = {1}; use(p); }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "p", {}, [](auto error) {
      return has_return_problem(error, c23::DirectIntCallProblem::incompatible_address_argument);
    });
  }
  reject.operator()<c23::IntReturnBodyError>(
      "int f(int *a, unsigned int *b) { return a == b; }", "b", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unsupported_identifier_operand);
  });
  // N3096 §§6.5.2.1, 6.5.6, 6.5.16.1. A void pointer can carry an
  // address, but its pointee is incomplete and keeps its qualifiers.
  for (const auto text : {"int f(void *p) { return p + 1 == p; }", "int f(const void *p) { return 1 + p == p; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "p", {}, [](auto error) {
      return has_return_problem(error, c23::IntExpressionProblem::unsupported_identifier_operand);
    });
  }
  for (const auto text : {"int f(void *p) { return p[0]; }", "int f(const void *p) { return 0[p]; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "[", {}, [](auto error) {
      return has_return_problem(error, c23::IntExpressionProblem::unsupported_identifier_operand);
    });
  }
  for (const auto text : {"void g(void *); void f(const void *p) { g(p); }",
                          "void g(int *); void f(const void *p) { g(p); }",
                          "void g(void *); void f(const int *p) { g(p); }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "p", {}, [](auto error) {
      return has_return_problem(error, c23::DirectIntCallProblem::discarded_pointer_qualifiers);
    });
  }
  // An update inside the RHS does not make the whole statement a step.
  for (const auto text : {"void f(int *p) { *p = 1 2; }",
                          "void f(int *p) { (*p) = 1 2; }",
                          "void f(int *p) { p[0] += 1 2; }",
                          "void f(int *p, int i) { (*p) += i++ 2; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "2", {}, [](auto error) {
      return has_return_problem(error, c23::IntExpressionProblem::unsupported_token);
    });
  }
  reject.operator()<c23::IntReturnBodyError>("void f(int *p) { (*p)++ 2; }", "2", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::unexpected_for_step_tail);
  });
  reject.operator()<c23::IntReturnBodyError>("int f(int *p) { return p[]; }", "]", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::expected_expression);
  });
  reject.operator()<c23::IntReturnBodyError>("int f(int *p) { return p[0; }", ";", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unsupported_token);
  });
  for (const auto text : {"int f(int *p) { return p[p]; }", "int f(int i) { return i[1]; }"}) {
    reject.operator()<c23::IntReturnBodyError>(text, "[", {}, [](auto error) {
      return has_return_problem(error, c23::IntExpressionProblem::unsupported_identifier_operand);
    });
  }
  reject.operator()<c23::IntReturnBodyError>(
      "int f(void) { if (1) { int x = 1; } else { return x; } return 0; }", "x", {}, [](auto error) {
    return has_return_problem(error, c23::IntExpressionProblem::unresolved_identifier);
  });
  {
    constexpr std::string_view text = "int f(void) { { return 1; } }";
    const auto input = pp::preprocess(session, text, "/c23-unit/nested-return.c");
    const auto functions = analyze(input.region, owner);
    check(input.diags.empty() && functions && functions->size() == 1 && functions->front().definition, text);
  }
  {
    // N3096 §6.9.1. Both calls discard the result on the live-end path.
    constexpr std::string_view text =
        "int f(int n) { { if (n) return 1; } } "
        "int *g(int n) { if (n) return nullptr; } "
        "void use(void) { f(0); g(0); }";
    const auto input = pp::preprocess(session, text, "/c23-unit/discard-result.c");
    const auto functions = analyze(input.region, owner);
    check(input.diags.empty() && functions && functions->size() == 3 &&
          (*functions)[0].definition && (*functions)[0].definition->body.discardable_fallthrough &&
          (*functions)[1].definition && (*functions)[1].definition->body.discardable_fallthrough &&
          (*functions)[2].definition, text);
  }
  reject.operator()<c23::IntReturnBodyError>("int *g(void) { return; }", ";", {}, [](auto error) {
    return has_return_problem(error, c23::IntReturnBodyProblem::missing_return_value);
  });
  return unit::result("c23.translation_unit");
}
