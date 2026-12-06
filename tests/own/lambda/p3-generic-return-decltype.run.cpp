// CHECKS: same trailing
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only (split from p3-generic-return-types): a trailing return type that
// depends on a generic lambda's parameters ([expr.prim.lambda.closure], [dcl.type.decltype]).
// XFAIL: ycxx decltype of a type-dependent expression in a declared type, #199
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  auto trailing = [](auto x) -> decltype(x + 1L) { return x + 1L; };
  checks.fail_if("same", (!same<decltype(trailing('a')), long>::value) ? true : false);
  checks.fail_if("trailing", (trailing(1) != 2L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
