// CHECKS: add5-6 add7 same-1-l add5-5 same-add5 same-add5-2 triple-12 same-1 triple-6
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a generic lambda returned from a function (by a deduced return type)
// keeps its captured copy, and its function call operator template is instantiated by calls made
// later by the caller ([expr.prim.lambda.closure], [expr.prim.lambda.capture], [dcl.spec.auto.general]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

auto adder(int k) {
  return [k](auto x) { return x + k; };
}
auto multiplier(int k) {
  return [k]<class T>(T x) { return static_cast<T>(x * k); };
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  auto add5 = adder(5);
  auto add7 = adder(7);
  checks.fail_if("add5-6", (add5(1) != 6) ? true : false);
  checks.fail_if("add7", (add7(1L) != 8L) ? true : false);
  checks.fail_if("same-1-l", (!same<decltype(add5(1L)), long>::value) ? true : false);
  checks.fail_if("add5-5", (add5('\0') != 5) ? true : false);
  checks.fail_if("same-add5", (!same<decltype(add5), decltype(add7)>::value) ? true : false);
  checks.fail_if("same-add5-2", (!same<decltype(add5), decltype(adder(0))>::value) ? true : false);
  auto triple = multiplier(3);
  checks.fail_if("triple-12", (triple(4) != 12) ? true : false);
  checks.fail_if("same-1", (!same<decltype(triple('\1')), char>::value) ? true : false);
  checks.fail_if("triple-6", (triple('\2') != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
