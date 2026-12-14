import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.direct_prototype;
import ycxx.lex;
import ycxx.unit;

using namespace ycxx::ast;
using ycxx::c23::BuiltinSpecifierError;
using ycxx::c23::BuiltinSpecifierProblem;
using ycxx::c23::PrototypeError;
using ycxx::c23::PrototypeProblem;
using ycxx::c23::parse_direct_prototype;
using ycxx::lex::Tk;
using ycxx::lex::Tok;
using ycxx::unit::check;

int main() {
  Interners in;
  const auto int_type = builtin(in, Builtin::int_);
  auto parse = [&](std::initializer_list<Tok> tokens) {
    return parse_direct_prototype(in, int_type, Compatibility::spec, tokens, 10);
  };
  auto function = [&](QualType function_type) { return in.types.get<TFunction>(function_type); };

  auto empty = parse({{Tk::l_paren}, {Tk::r_paren}, {Tk::semi}});
  auto empty_void = parse({{Tk::l_paren}, {Tk::kw_void}, {Tk::r_paren}, {Tk::l_brace}});
  check(empty && empty_void && empty->parameters.empty() && empty_void->parameters.empty(), "both spellings are empty");
  check(empty && empty_void && empty->function_type == empty_void->function_type, "both spellings have one type");
  check(empty && empty->next_token == 12 && empty_void && empty_void->next_token == 13, "stop after closing delimiter");
  check(empty && function(empty->function_type).linkage == LangLinkage::c, "use C function linkage");
  check(empty && empty->function_type != function_type(in, int_type, {}), "C and C++ signatures retain linkage identity");

  auto typed = parse({{Tk::l_paren}, {Tk::kw_const}, {Tk::kw_int}, {Tk::identifier, 0, 3},
                      {Tk::comma}, {Tk::kw_const}, {Tk::kw_char}, {Tk::star},
                      {Tk::kw_volatile}, {Tk::kw_const}, {Tk::r_paren}});
  check(typed && typed->parameters.size() == 2 && typed->next_token == 21, "parse named and unnamed parameters");
  if (typed && typed->parameters.size() == 2) {
    const auto pointer = pointer_to(in, builtin(in, Builtin::char_, Cv::const_));
    const auto& first = typed->parameters[0];
    const auto& second = typed->parameters[1];
    check(first.begin == 11 && first.end == 14 && first.name == 13, "retain first parameter source locations");
    check(second.begin == 15 && second.end == 20 && !second.name, "retain unnamed parameter range");
    check(first.object_type == with_cv(int_type, Cv::const_) &&
          second.object_type == with_cv(pointer, Cv::const_volatile), "retain parameter object qualifications");
    const auto params = in.seqs.elements(function(typed->function_type).params);
    check(params.size() == 2 && params[0] == int_type && params[1] == pointer,
          "normalize top-level qualifiers, preserve pointee const in the function type");
  }

  auto variadic_only = parse({{Tk::l_paren}, {Tk::ellipsis}, {Tk::r_paren}});
  auto typed_variadic = parse({{Tk::l_paren}, {Tk::kw_double}, {Tk::comma}, {Tk::ellipsis}, {Tk::r_paren}});
  check(variadic_only && variadic_only->parameters.empty() && function(variadic_only->function_type).variadic,
        "ellipsis alone has no fixed parameter");
  check(typed_variadic && typed_variadic->parameters.size() == 1 && function(typed_variadic->function_type).variadic,
        "ellipsis after a fixed parameter");
  auto void_pointer = parse({{Tk::l_paren}, {Tk::kw_void}, {Tk::star}, {Tk::r_paren}});
  check(void_pointer && void_pointer->parameters.size() == 1 &&
        void_pointer->parameters[0].object_type == pointer_to(in, builtin(in, Builtin::void_)),
        "pointer to void is an ordinary parameter");

  for (auto cv : {Cv::const_, Cv::volatile_}) {
    for (auto mode : {Compatibility::spec, Compatibility::gcc, Compatibility::clang}) {
      const Tok tokens[] = {{Tk::l_paren}, {Tk::r_paren}};
      auto result = parse_direct_prototype(in, with_cv(int_type, cv), mode, tokens, 0);
      const auto expected_cv = mode == Compatibility::clang ? cv : Cv::none;
      check(result && cv_of(function(result->function_type).ret) == expected_cv,
            "return qualification contributes to the function type only in clang mode");
    }
  }
  const Tok no_params[] = {{Tk::l_paren}, {Tk::r_paren}};
  const auto pointer_to_const = pointer_to(in, with_cv(int_type, Cv::const_));
  auto pointer_return = parse_direct_prototype(in, with_cv(pointer_to_const, Cv::volatile_),
                                               Compatibility::spec, no_params, 0);
  check(pointer_return && function(pointer_return->function_type).ret == pointer_to_const,
        "unqualify the return type without unqualifying its pointee");

  auto expect_failure = [&](std::initializer_list<Tok> tokens, PrototypeProblem problem, u32 token,
                            std::optional<u32> prior = std::nullopt) {
    auto result = parse(tokens);
    const auto* error = result ? nullptr : std::get_if<PrototypeError>(&result.error());
    check(error && error->problem == problem && error->token == token && error->prior_token == prior,
          "reject with the specific source token and problem");
  };
  expect_failure({{Tk::l_paren}, {Tk::identifier, 0, 1}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_type, 11);
  expect_failure({{Tk::l_paren}, {Tk::kw_void}, {Tk::identifier, 0, 1}, {Tk::r_paren}},
                 PrototypeProblem::invalid_void_parameter, 12);
  expect_failure({{Tk::l_paren}, {Tk::kw_const}, {Tk::kw_void}, {Tk::r_paren}},
                 PrototypeProblem::invalid_void_parameter, 11);
  expect_failure({{Tk::l_paren}, {Tk::kw_void}, {Tk::comma}, {Tk::ellipsis}, {Tk::r_paren}},
                 PrototypeProblem::invalid_void_parameter, 11);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::comma}, {Tk::r_paren}},
                 PrototypeProblem::expected_parameter_type, 13);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::l_square}, {Tk::r_square}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_declarator, 12);
  expect_failure({{Tk::l_paren}, {Tk::kw_void}, {Tk::identifier, 0, 1}, {Tk::l_paren},
                  {Tk::kw_int}, {Tk::r_paren}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_declarator, 13);
  expect_failure({{Tk::l_paren}, {Tk::kw_void}, {Tk::l_paren}, {Tk::identifier, 0, 1},
                  {Tk::r_paren}, {Tk::l_paren}, {Tk::kw_int}, {Tk::r_paren}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_declarator, 12);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 4}, {Tk::comma},
                  {Tk::kw_int}, {Tk::identifier, 0, 4}, {Tk::r_paren}},
                 PrototypeProblem::repeated_parameter_name, 15, 12);
  expect_failure({{Tk::l_paren}, {Tk::ellipsis}, {Tk::comma}, {Tk::kw_int}, {Tk::r_paren}},
                 PrototypeProblem::expected_close_paren, 12);

  auto bad_builtin = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::kw_float}, {Tk::r_paren}});
  const auto* error = bad_builtin ? nullptr : std::get_if<BuiltinSpecifierError>(&bad_builtin.error());
  check(error && error->problem == BuiltinSpecifierProblem::incompatible && error->token == 12,
        "preserve the builtin specifier failure through the prototype parser");
  return ycxx::unit::result("c23.direct_prototype");
}
