// STDOUT-CHECKS: ordered-values string-values
// P2688R6 §6.2, §12.4: predicate patterns, comparison categories, constant evaluation and
// `match constexpr`.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx comparison-category domains and match constexpr (#1924)
// STDOUT: large small less unordered
// STDOUT: text binary
#include <compare>
#include <cstdio>
#include <string_view>

constexpr bool is_at_least_five(int subject) { return subject >= 5; }

constexpr std::string_view size(int value) {
  return match (value) {
    case is_at_least_five => "large";
    case _ => "small";
  };
}

constexpr std::string_view describe(std::partial_ordering order) {
  return match (order) {
    case std::partial_ordering::less => "less";
    case std::partial_ordering::equivalent => "equivalent";
    case std::partial_ordering::greater => "greater";
    case std::partial_ordering::unordered => "unordered";
  };
}

static_assert(size(7) == "large");
static_assert(describe(1 <=> 2) == "less");

enum class Format { text, binary };

template <Format format>
constexpr std::string_view parse() {
  return match constexpr (format) {
    case Format::text => "text";
    case Format::binary => "binary";
  };
}

int main() {
  double nan = __builtin_nan("");
  std::printf("%s %s %s %s\n", size(9).data(), size(1).data(), describe(1.0 <=> 2.0).data(), describe(nan <=> 1.0).data());
  std::printf("%s %s\n", parse<Format::text>().data(), parse<Format::binary>().data());
}
