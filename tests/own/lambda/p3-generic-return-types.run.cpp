// CHECKS: same-i same-c same-i-2 i-value-9 same-1-l wrap same-i-3 i-value-0
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: each specialization of a generic lambda's function call operator deduces
// its own return type ([expr.prim.lambda.closure], [dcl.spec.auto.general], [dcl.fct]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

struct Wrapped { int v; };

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  auto deref = [](auto p) { return *p; };
  int i = 3;
  char c = 'c';
  checks.fail_if("same-i", (!same<decltype(deref(&i)), int>::value) ? true : false);
  checks.fail_if("same-c", (!same<decltype(deref(&c)), char>::value) ? true : false);
  auto ref = [](auto& x) -> auto& { return x; };
  checks.fail_if("same-i-2", (!same<decltype(ref(i)), int&>::value) ? true : false);
  ref(i) = 9;
  checks.fail_if("i-value-9", (i != 9) ? true : false);
  auto wrap = [](auto x) { return Wrapped{static_cast<int>(x)}; };
  checks.fail_if("same-1-l", (!same<decltype(wrap(1L)), Wrapped>::value) ? true : false);
  checks.fail_if("wrap", (wrap('\5').v != 5) ? true : false);
  auto none = [](auto& x) { x = 0; };
  checks.fail_if("same-i-3", (!same<decltype(none(i)), void>::value) ? true : false);
  none(i);
  checks.fail_if("i-value-0", (i != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
