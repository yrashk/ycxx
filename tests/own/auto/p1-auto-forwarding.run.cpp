// CHECKS: x-value r-value r2 lc
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `auto&&` is a forwarding reference: an lvalue initializer deduces an lvalue
// reference, an rvalue an rvalue reference ([dcl.type.auto.deduct], [temp.deduct.call]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

int make() { return 8; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int x = 1;
  auto&& l = x;
  static_assert(same<decltype(l), int&>::value);
  l = 2;
  checks.fail_if("x-value", (x != 2) ? true : false);
  const int c = 3;
  auto&& lc = c;
  static_assert(same<decltype(lc), const int&>::value);
  auto&& r = make();
  static_assert(same<decltype(r), int&&>::value);
  r = 9;
  checks.fail_if("r-value", (r != 9) ? true : false);
  auto&& r2 = 40 + 2;
  static_assert(same<decltype(r2), int&&>::value);
  checks.fail_if("r2", (r2 != 42) ? true : false);
  checks.fail_if("lc", (lc != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
