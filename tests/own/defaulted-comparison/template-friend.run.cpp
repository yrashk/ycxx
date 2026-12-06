// CHECKS: w-w w-w-2
#include "../coverage-checks.h"
// [class.compare.default]: a class template's defaulted friend `operator==`, and the rewritten
// `!=` that uses it ([over.match.oper]).
template <class T> struct W {
  T v;
  friend constexpr bool operator==(W, W) noexcept = default;
};
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("w-w", bool(W<int>{1} == W<int>{1}));
  checks.check("w-w-2", bool(W<int>{1} != W<int>{2}));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
