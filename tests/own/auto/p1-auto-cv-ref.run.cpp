// CHECKS: x-value cr rk tmp a-value
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `const auto`, `auto&` and `const auto&` at block scope; `auto&` keeps the
// referent's cv-qualification and binds to the object ([dcl.spec.auto.general],
// [dcl.type.auto.deduct], [dcl.init.ref]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  int x = 1;
  const auto a = x;
  static_assert(same<decltype(a), const int>::value);
  auto& r = x;
  static_assert(same<decltype(r), int&>::value);
  r = 10;
  checks.fail_if("x-value", (x != 10) ? true : false);
  const auto& cr = x;
  static_assert(same<decltype(cr), const int&>::value);
  x = 11;
  checks.fail_if("cr", (cr != 11) ? true : false);
  const int k = 4;
  auto& rk = k;
  static_assert(same<decltype(rk), const int&>::value);
  checks.fail_if("rk", (rk != 4) ? true : false);
  const auto& tmp = 5 + 6;
  static_assert(same<decltype(tmp), const int&>::value);
  checks.fail_if("tmp", (tmp != 11) ? true : false);
  checks.fail_if("a-value", (a != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
