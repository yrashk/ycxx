import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.sema.integer_literal;
import ycxx.unit;

using namespace ycxx;
using enum ast::Builtin;
using enum lex::IntSuffix;
using sema::ordinary_integer_candidates;
using sema::select_integer_literal_type;
using unit::check;

int main() {
  // Exact type identity matters even where long and long long have equal widths.
  const auto candidates = [](lex::IntSuffix suffix, bool decimal, std::initializer_list<ast::Builtin> expected) {
    check(std::ranges::equal(ordinary_integer_candidates(suffix, decimal), expected), "first-fit order matches the standard");
  };
  candidates(none, true, {int_, long_, long_long});
  candidates(none, false, {int_, unsigned_int, long_, unsigned_long, long_long, unsigned_long_long});
  candidates(u, true, {unsigned_int, unsigned_long, unsigned_long_long});
  candidates(u, false, {unsigned_int, unsigned_long, unsigned_long_long});
  candidates(l, true, {long_, long_long});
  candidates(l, false, {long_, unsigned_long, long_long, unsigned_long_long});
  candidates(ul, true, {unsigned_long, unsigned_long_long});
  candidates(ul, false, {unsigned_long, unsigned_long_long});
  candidates(ll, true, {long_long});
  candidates(ll, false, {long_long, unsigned_long_long});
  candidates(ull, true, {unsigned_long_long});
  candidates(ull, false, {unsigned_long_long});
  for (const auto suffix : {z, uz}) {
    candidates(suffix, true, {});
    candidates(suffix, false, {});
  }

  constexpr ast::u64 int_boundary = 1ULL << 31;
  constexpr ast::u64 unsigned_int_boundary = 1ULL << 32;
  constexpr ast::u64 signed_boundary = 1ULL << 63;
  constexpr ast::u64 unsigned_max = std::numeric_limits<ast::u64>::max();
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin, &ast::wasm32_unknown}) {
    const auto choose = [target](lex::IntSuffix suffix, bool decimal, ast::u64 magnitude) {
      return select_integer_literal_type(*target, ordinary_integer_candidates(suffix, decimal), magnitude);
    };
    const bool ilp32 = target == &ast::wasm32_unknown;
    const auto wide_signed = ilp32 ? long_long : long_;
    const auto wide_unsigned = ilp32 ? unsigned_long_long : unsigned_long;
    check(choose(none, true, 0) == int_, "zero fits the first signed candidate");
    check(choose(none, true, int_boundary - 1) == int_, "decimal INT_MAX still uses int");
    check(choose(none, true, int_boundary) == wide_signed, "decimal 2^31 uses the first wider signed type");
    check(choose(none, false, int_boundary) == unsigned_int, "nondecimal 2^31 uses unsigned int");
    check(choose(none, false, unsigned_int_boundary - 1) == unsigned_int, "nondecimal UINT_MAX still uses unsigned int");
    check(choose(none, false, unsigned_int_boundary) == wide_signed, "nondecimal 2^32 uses the first wider signed type");
    check(choose(u, true, unsigned_int_boundary - 1) == unsigned_int &&
          choose(u, true, unsigned_int_boundary) == wide_unsigned,
          "decimal unsigned suffix advances to a wider unsigned type only above UINT_MAX");
    check(choose(l, false, unsigned_int_boundary) == wide_signed, "nondecimal long suffix skips narrower candidates");
    check(choose(l, false, unsigned_max) == wide_unsigned, "nondecimal long suffix chooses the first type fitting UINT64_MAX");
    check(choose(ll, false, unsigned_max) == unsigned_long_long, "nondecimal maximal long long suffix keeps its rank");
    check(choose(ull, true, unsigned_max) == unsigned_long_long, "unsigned long long admits UINT64_MAX");
    check(choose(none, true, signed_boundary - 1) == wide_signed, "signed decimal admits INT64_MAX");
    check(!choose(none, true, signed_boundary) && !choose(ll, true, signed_boundary),
          "ordinary signed decimal lists have no type for 2^63");
    for (const auto suffix : {z, uz}) {
      check(!choose(suffix, true, 1) && !choose(suffix, false, 1), "language-specific suffixes have no ordinary type");
    }

    // N3096 §6.4.4.1/6, N3220 §6.4.4.2/6 and [lex.icon]. Check the
    // decoded token and the exact type and bits published to the common AST.
    ast::Interners in;
    const auto verify = [&](ast::u8 base, lex::IntSuffix suffix, ast::u64 magnitude, ast::Builtin expected) {
      lex::Literal token;
      token.base = base;
      token.int_suffix = suffix;
      token.value = magnitude;
      const auto selected = select_integer_literal_type(*target, token);
      check(selected == expected, "the decoded token selects the first fitting target type");
      if (!selected) return;
      const auto node = sema::integer_literal_node(in, *target, *selected, magnitude);
      const auto type = ast::builtin(in, expected);
      check(node.info == ast::ExprInfo{type, ast::ValueCategory::prvalue, 0, 0},
            "an ordinary integer literal is an unqualified prvalue without flags or bit-field width");
      check(node.value == in.intern_value(ast::VInt{type, {magnitude, 0}}),
            "the interned integer preserves its exact rank and unsigned magnitude");
    };
    verify(10, none, 0, int_);
    verify(10, none, int_boundary, wide_signed);
    verify(16, none, int_boundary, unsigned_int);
    verify(8, l, int_boundary, ilp32 ? unsigned_long : long_);
    verify(2, u, unsigned_int_boundary, wide_unsigned);
    verify(16, ul, unsigned_max, wide_unsigned);
    verify(10, ll, signed_boundary - 1, long_long);
    verify(10, ull, unsigned_max, unsigned_long_long);

    lex::Literal token;
    token.base = 10;
    token.value = signed_boundary;
    check(!select_integer_literal_type(*target, token), "a decimal token exceeding every signed candidate has no type");
    token.value = 1;
    token.overflow = true;
    check(!select_integer_literal_type(*target, token), "overflow cannot be hidden by a small low word");
    token.overflow = false;
    token.ud_suffix = 0;
    check(select_integer_literal_type(*target, token) == int_, "the caller owns user-defined suffix handling");
    token.ud_suffix = lex::no_name;
    for (const auto suffix : {wb, uwb, z, uz}) {
      token.int_suffix = suffix;
      check(!select_integer_literal_type(*target, token), "bit-precise and size suffixes need language-specific handling");
    }
  }
  return unit::result("sema.integer_literal");
}
