// Ordinary builtin candidates for C23 and C++26 integer constants.
export module ycxx.sema.integer_literal;

import std;
import ycxx.ast;
import ycxx.lex;

export namespace ycxx::sema {

// First representable type wins. C23 N3096 §6.4.4.1/6, N3220 §6.4.4.2/6,
// and C++ [lex.icon]. Language-specific suffixes and diagnostics stay with
// their callers. An empty span means the suffix is outside this table.
constexpr std::span<const ast::Builtin> ordinary_integer_candidates(lex::IntSuffix suffix, bool decimal) {
  using enum ast::Builtin;
  static constexpr std::array decimal_types{int_, long_, long_long};
  static constexpr std::array nondecimal_types{int_, unsigned_int, long_, unsigned_long, long_long, unsigned_long_long};
  static constexpr std::array unsigned_types{unsigned_int, unsigned_long, unsigned_long_long};
  const std::span<const ast::Builtin> signed_decimal = decimal_types;
  const std::span<const ast::Builtin> all_nondecimal = nondecimal_types;
  const std::span<const ast::Builtin> all_unsigned = unsigned_types;
  switch (suffix) {
    case lex::IntSuffix::none: return decimal ? signed_decimal : all_nondecimal;
    case lex::IntSuffix::u: return all_unsigned;
    case lex::IntSuffix::l: return decimal ? signed_decimal.last(2) : all_nondecimal.last(4);
    case lex::IntSuffix::ul: return all_unsigned.last(2);
    case lex::IntSuffix::ll: return decimal ? signed_decimal.last(1) : all_nondecimal.last(2);
    case lex::IntSuffix::ull: return all_unsigned.last(1);
    case lex::IntSuffix::z:
    case lex::IntSuffix::uz:
    case lex::IntSuffix::wb:
    case lex::IntSuffix::uwb: return {};
  }
  std::unreachable();
}

// Pick the first candidate that holds the signless literal's magnitude.
std::optional<ast::Builtin> select_integer_literal_type(
    const ast::Target& target, std::span<const ast::Builtin> candidates, ast::u64 magnitude) {
  const auto width = ast::u32(std::bit_width(magnitude));
  for (const auto candidate : candidates)
    if (ast::represents(target, candidate, width, false)) return candidate;
  return std::nullopt;
}

}  // namespace ycxx::sema
