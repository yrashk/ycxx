// CHECKS: add add10 same-5 same-1 curry3 partial-456 partial-457-l compose-11 compose-12-l
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: nested generic lambdas: a generic lambda returns another generic lambda
// that captures the first one's parameter by copy, so `curry(a)(b)(c)` instantiates three function
// call operator templates ([expr.prim.lambda.closure], [expr.prim.lambda.capture]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  auto add = [](auto a) { return [a](auto b) { return a + b; }; };
  checks.fail_if("add", (add(1)(2) != 3) ? true : false);
  auto add10 = add(10L);
  checks.fail_if("add10", (add10(5) != 15L) ? true : false);
  checks.fail_if("same-5", (!same<decltype(add10(5)), long>::value) ? true : false);
  checks.fail_if("same-1", (!same<decltype(add('\1')('\1')), int>::value) ? true : false);
  auto curry3 = [](auto a) {
    return [a](auto b) { return [a, b](auto c) { return a * 100 + b * 10 + c; }; };
  };
  checks.fail_if("curry3", (curry3(1)(2)(3) != 123) ? true : false);
  auto partial = curry3(4)('\5');
  checks.fail_if("partial-456", (partial(6) != 456) ? true : false);
  checks.fail_if("partial-457-l", (partial(7L) != 457L) ? true : false);
  auto compose = [](auto f, auto g) { return [f, g](auto x) { return f(g(x)); }; };
  auto inc = [](auto x) { return x + 1; };
  auto dbl = [](auto x) { return x * 2; };
  checks.fail_if("compose-11", (compose(inc, dbl)(5) != 11) ? true : false);
  checks.fail_if("compose-12-l", (compose(dbl, inc)(5L) != 12L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
