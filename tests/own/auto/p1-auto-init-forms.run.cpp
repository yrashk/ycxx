// CHECKS: a-value b-value c-value e
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `auto x{e}` with a single element and `auto x(e)` deduce the type of e, as
// `auto x = e` does ([dcl.type.auto.deduct], [dcl.init.list]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  auto a{5};
  static_assert(same<decltype(a), int>::value);
  auto b(6L);
  static_assert(same<decltype(b), long>::value);
  char ch = 'z';
  auto c{ch};
  static_assert(same<decltype(c), char>::value);
  auto d(ch);
  static_assert(same<decltype(d), char>::value);
  const int k = 2;
  auto e{k};
  static_assert(same<decltype(e), int>::value);
  checks.fail_if("a-value", (a != 5) ? true : false);
  checks.fail_if("b-value", (b != 6) ? true : false);
  checks.fail_if("c-value", (c != 'z' || d != 'z') ? true : false);
  checks.fail_if("e", (e != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
