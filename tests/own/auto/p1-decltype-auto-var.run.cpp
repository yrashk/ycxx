// CHECKS: x-value g-value e
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `decltype(auto)` variables: an unparenthesized id-expression gives its
// declared type, a parenthesized one an lvalue reference, a call returning a reference keeps it
// ([dcl.type.auto.deduct], [dcl.type.decltype]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

int g = 1;
int& ref() { return g; }
int val() { return 2; }

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int x = 5;
  const int cx = 6;
  decltype(auto) a = x;
  static_assert(same<decltype(a), int>::value);
  decltype(auto) b = (x);
  static_assert(same<decltype(b), int&>::value);
  b = 7;
  checks.fail_if("x-value", (x != 7) ? true : false);
  decltype(auto) c = cx;
  static_assert(same<decltype(c), const int>::value);
  decltype(auto) d = ref();
  static_assert(same<decltype(d), int&>::value);
  d = 8;
  checks.fail_if("g-value", (g != 8) ? true : false);
  decltype(auto) e = val();
  static_assert(same<decltype(e), int>::value);
  decltype(auto) h = x + 1;
  static_assert(same<decltype(h), int>::value);
  checks.fail_if("e", (e != 2 || h != 8 || a != 5 || c != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
