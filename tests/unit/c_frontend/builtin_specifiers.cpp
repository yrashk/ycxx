// The C23 declaration-analysis API retains the first invalid region token and interns the
// same qualified handle as other consumers of the AST.
import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.lex;
import ycxx.unit;

using ycxx::ast::Builtin;
using ycxx::ast::Cv;
using ycxx::ast::u32;
using ycxx::c23::BuiltinSpecifierProblem;
using ycxx::c23::BuiltinSpecifiers;
using ycxx::lex::Tk;
using ycxx::unit::check;

int main() {
  ycxx::ast::Interners in;
  auto expect_type = [&](std::initializer_list<Tk> kinds, Builtin type, Cv qualifiers = Cv::none) {
    BuiltinSpecifiers specifiers;
    u32 token = 0;
    for (Tk kind : kinds) check(specifiers.add(kind, token++), "recognized type token");
    const auto result = specifiers.resolve(in);
    check(result && *result == ycxx::ast::builtin(in, type, qualifiers), "canonical qualified builtin");
  };

  // N3096 6.7.2 and N3220 6.7.3.1 permit each multiset in any order.
  expect_type({Tk::kw_unsigned, Tk::kw_int, Tk::kw_long, Tk::kw_long}, Builtin::unsigned_long_long);
  expect_type({Tk::kw_long, Tk::kw_const, Tk::kw_unsigned, Tk::kw_long, Tk::kw_volatile,
               Tk::kw_int, Tk::kw_const}, Builtin::unsigned_long_long, Cv::const_volatile);
  expect_type({Tk::kw_int, Tk::kw_long, Tk::kw_long, Tk::kw_signed}, Builtin::long_long);
  expect_type({Tk::kw_int, Tk::kw_long, Tk::kw_unsigned}, Builtin::unsigned_long);
  expect_type({Tk::kw_signed, Tk::kw_long}, Builtin::long_);
  expect_type({Tk::kw_unsigned}, Builtin::unsigned_int);
  expect_type({Tk::kw_int}, Builtin::int_);
  expect_type({Tk::kw_short, Tk::kw_int, Tk::kw_signed}, Builtin::short_);
  expect_type({Tk::kw_double, Tk::kw_long}, Builtin::long_double);
  expect_type({Tk::kw_long, Tk::kw_double}, Builtin::long_double);
  expect_type({Tk::kw_float}, Builtin::float_);
  expect_type({Tk::kw_double}, Builtin::double_);
  expect_type({Tk::kw_void}, Builtin::void_);
  expect_type({Tk::kw_char}, Builtin::char_);
  expect_type({Tk::kw_char, Tk::kw_signed}, Builtin::signed_char);
  expect_type({Tk::kw_char, Tk::kw_unsigned}, Builtin::unsigned_char);
  expect_type({Tk::kw_bool}, Builtin::bool_);
  expect_type({Tk::kw_signed}, Builtin::int_);
  expect_type({Tk::kw_int, Tk::kw_unsigned, Tk::kw_short}, Builtin::unsigned_short);

  auto expect_error = [&](std::initializer_list<Tk> kinds, BuiltinSpecifierProblem problem, u32 invalid) {
    BuiltinSpecifiers specifiers;
    u32 token = 10;
    for (Tk kind : kinds) check(specifiers.add(kind, token++), "recognized invalid type token");
    const auto result = specifiers.resolve(in);
    check(!result && result.error().problem == problem && result.error().token == invalid,
          "first invalid token and reason survive later tokens");
  };

  expect_error({Tk::kw_int, Tk::kw_const, Tk::kw_int, Tk::kw_long}, BuiltinSpecifierProblem::repeated, 12);
  expect_error({Tk::kw_long, Tk::kw_long, Tk::kw_long}, BuiltinSpecifierProblem::repeated, 12);
  expect_error({Tk::kw_long, Tk::kw_double, Tk::kw_long}, BuiltinSpecifierProblem::incompatible, 12);
  expect_error({Tk::kw_long, Tk::kw_long, Tk::kw_double}, BuiltinSpecifierProblem::incompatible, 12);
  expect_error({Tk::kw_signed, Tk::kw_unsigned, Tk::kw_int}, BuiltinSpecifierProblem::incompatible, 11);
  expect_error({Tk::kw_unsigned, Tk::kw_signed, Tk::kw_int}, BuiltinSpecifierProblem::incompatible, 11);
  expect_error({Tk::kw_float, Tk::kw_int}, BuiltinSpecifierProblem::incompatible, 11);
  expect_error({Tk::kw_short, Tk::kw_const, Tk::kw_long, Tk::kw_short}, BuiltinSpecifierProblem::incompatible, 12);
  expect_error({Tk::kw_unsigned, Tk::kw_volatile, Tk::kw_unsigned, Tk::kw_signed}, BuiltinSpecifierProblem::repeated, 12);

  BuiltinSpecifiers empty;
  check(!empty.add(Tk::kw_extern, 0), "storage specifier belongs to the caller");
  check(!empty.add(Tk::kw_struct, 1), "record specifier belongs to the caller");
  check(!empty.add(Tk::identifier, 2), "identifier belongs to the caller");
  check(empty.add(Tk::kw_volatile, 3), "recognize qualifier without inferring a builtin");
  const auto unresolved = empty.resolve(in);
  check(unresolved && !*unresolved && empty.qualifiers() == Cv::volatile_,
        "record the qualifier and leave inference to the declaration");
  return ycxx::unit::result("c23.builtin_specifiers");
}
