// CHECKS: g-value-5 g-value-6 by-value sum
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: a `decltype(auto)` return type is decltype of the returned expression: an
// id-expression gives its declared type, a parenthesized lvalue an lvalue reference, a call its
// return type ([dcl.type.auto.deduct], [dcl.type.decltype], [stmt.return]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

int g = 1;
int& ref() { return g; }
decltype(auto) by_value() { return g; }
decltype(auto) by_ref() { return (g); }
decltype(auto) forward_ref() { return ref(); }
decltype(auto) sum() { return g + 1; }

static_assert(same<decltype(by_value()), int>::value);
static_assert(same<decltype(by_ref()), int&>::value);
static_assert(same<decltype(forward_ref()), int&>::value);
static_assert(same<decltype(sum()), int>::value);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  by_ref() = 5;
  checks.fail_if("g-value-5", (g != 5) ? true : false);
  forward_ref() = 6;
  checks.fail_if("g-value-6", (g != 6) ? true : false);
  checks.fail_if("by-value", (by_value() != 6) ? true : false);
  checks.fail_if("sum", (sum() != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
