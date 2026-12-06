// CHECKS: sizeof-arr tag v-value sq
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: an immediately invoked lambda initializes a constexpr local variable, and a
// constexpr closure object is called in later constant expressions such as an array bound and a
// template argument ([expr.prim.lambda.closure], [dcl.constexpr], [expr.const]).
template<int N> struct tag { static constexpr int value = N; };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  constexpr int v = [](int x) { return x * 2; }(3);
  static_assert(v == 6);
  constexpr auto sq = [](int x) { return x * x; };
  static_assert(sq(5) == 25);
  int arr[sq(3)] = {};
  checks.fail_if("sizeof-arr", (sizeof(arr) != 9 * sizeof(int)) ? true : false);
  checks.fail_if("tag", (tag<sq(4)>::value != 16) ? true : false);
  constexpr auto twice = [](auto x) { return x + x; };
  constexpr long big = twice(100000L);
  static_assert(big == 200000L);
  checks.fail_if("v-value", (v != 6) ? true : false);
  checks.fail_if("sq", (sq(v) != 36) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
