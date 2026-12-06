// CHECKS: i-value c-value l-value u d
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: plain `auto` at block scope deduces the initializer's type with top-level cv
// dropped ([dcl.spec.auto.general], [dcl.type.auto.deduct], [temp.deduct.call]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  auto i = 42;
  static_assert(same<decltype(i), int>::value);
  auto c = 'c';
  static_assert(same<decltype(c), char>::value);
  auto l = 5L;
  static_assert(same<decltype(l), long>::value);
  auto u = 7u;
  static_assert(same<decltype(u), unsigned>::value);
  const int ci = 3;
  auto d = ci;
  static_assert(same<decltype(d), int>::value);
  d = 9;
  checks.fail_if("i-value", (i != 42) ? true : false);
  checks.fail_if("c-value", (c != 'c') ? true : false);
  checks.fail_if("l-value", (l != 5) ? true : false);
  checks.fail_if("u", (u != 7) ? true : false);
  checks.fail_if("d", (d != 9 || ci != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
