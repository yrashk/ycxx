// CHECKS: cube neg
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: the constexpr specifier in a lambda-declarator makes the function call
// operator constexpr explicitly, for an ordinary and a generic lambda, with or without mutable
// ([expr.prim.lambda.general], [expr.prim.lambda.closure], [dcl.constexpr], [expr.const]).
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  constexpr auto cube = [](int x) constexpr { return x * x * x; };
  static_assert(cube(3) == 27);
  static_assert([]() constexpr { return 11; }() == 11);
  constexpr auto neg = [](auto x) constexpr -> decltype(x) { return -x; };
  static_assert(neg(4) == -4);
  static_assert(neg(4L) == -4L);
  static_assert([n = 2]() mutable constexpr { n *= 5; return n; }() == 10);
  static_assert([n = 2]() constexpr mutable { return ++n; }() == 3);
  checks.fail_if("cube", (cube(2) != 8) ? true : false);
  int runtime = 5;
  checks.fail_if("neg", (neg(runtime) != -5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
