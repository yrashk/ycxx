// CHECKS: e-a e-result
#include "../coverage-checks.h"
// [over.match.oper]/2, /3.4: rewritten candidates are also considered for enumeration operands.
// A scoped enumeration has no built-in comparison with another type, so the rewritten
// `operator<=>` is the only candidate.
#include "inputs/compare.hpp"

enum class E { a, b };
constexpr std::strong_ordering operator<=>(E e, int i) { return static_cast<int>(e) <=> i; }

static_assert(E::b > 0 && E::a < 1 && !(E::a > 0));
static_assert(5 > E::b && 0 >= E::a);  // reversed
static_assert((5 <=> E::b) > 0);      // synthesized: 0 <=> (E::b <=> 5)
static_assert(E::a < E::b);           // the built-in comparison of E

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("e-a", bool(E::a < 1));
  checks.check("e-result", bool(2 > E::b));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
