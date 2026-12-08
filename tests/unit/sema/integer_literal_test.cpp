import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.sema.integer_literal;
import ycxx.unit;

using namespace ycxx;
using enum ast::Builtin;
using enum lex::IntSuffix;
using sema::ordinary_integer_candidates;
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
  candidates(z, true, {});
  candidates(uz, false, {});

  for (const ast::Target* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    const auto choose = [target](lex::IntSuffix suffix, bool decimal, std::uint64_t magnitude) -> std::optional<ast::Builtin> {
      const auto types = ordinary_integer_candidates(suffix, decimal);
      const auto first = std::ranges::find_if(types, [&](ast::Builtin type) {
        return ast::represents(*target, type, static_cast<ast::u32>(std::bit_width(magnitude)), false);
      });
      if (first == types.end()) return std::nullopt;
      return *first;
    };
    check(choose(none, true, 2147483648) == long_, "decimal 2^31 uses long");
    check(choose(none, false, 0x80000000) == unsigned_int, "nondecimal 2^31 uses unsigned int");
    check(choose(l, false, 0xffffffffffffffff) == unsigned_long, "nondecimal maximal long suffix uses unsigned long");
    check(choose(ll, false, 0xffffffffffffffff) == unsigned_long_long, "nondecimal maximal long long suffix keeps its rank");
    check(!choose(none, true, 0x8000000000000000), "ordinary signed decimal list has no type for 2^63");
  }
  return unit::result("sema.integer_literal");
}
