// CHECKS: p-value a-value x-value c2
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: several declarators in one `auto` declaration, each deducing the same type,
// including a pointer and a reference declarator ([dcl.spec.auto.general],
// [dcl.type.auto.deduct]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int v = 3;
  auto a = 1, b = 2;
  static_assert(same<decltype(a), int>::value);
  static_assert(same<decltype(b), int>::value);
  auto x = v, *p = &v, &r = v;
  static_assert(same<decltype(x), int>::value);
  static_assert(same<decltype(p), int*>::value);
  static_assert(same<decltype(r), int&>::value);
  r = 4;
  checks.fail_if("p-value", (*p != 4) ? true : false);
  const auto c1 = 'a', c2 = 'b';
  static_assert(same<decltype(c2), const char>::value);
  checks.fail_if("a-value", (a + b != 3) ? true : false);
  checks.fail_if("x-value", (x != 3) ? true : false);
  checks.fail_if("c2", (c2 - c1 != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
