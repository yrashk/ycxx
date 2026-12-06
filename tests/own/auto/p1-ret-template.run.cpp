// CHECKS: twice-42 twice-6 x-value-2 x-value-4 first
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: function templates with deduced return types; each specialization deduces
// its own type when it is instantiated ([dcl.spec.auto.general], [dcl.type.auto.deduct],
// [temp.inst]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

template<class T> auto twice(T x) { return x + x; }
template<class T> auto& deref(T* p) { return *p; }
template<class T> decltype(auto) id(T& r) { return (r); }
template<class T> auto first(T (&a)[2]) { return a[0]; }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  static_assert(same<decltype(twice(1)), int>::value);
  static_assert(same<decltype(twice(2L)), long>::value);
  static_assert(same<decltype(twice('a')), int>::value);
  checks.fail_if("twice-42", (twice(21) != 42) ? true : false);
  checks.fail_if("twice-6", (twice(3L) != 6) ? true : false);
  int x = 1;
  static_assert(same<decltype(deref(&x)), int&>::value);
  deref(&x) = 2;
  checks.fail_if("x-value-2", (x != 2) ? true : false);
  static_assert(same<decltype(id(x)), int&>::value);
  id(x) = 4;
  checks.fail_if("x-value-4", (x != 4) ? true : false);
  char cs[2] = {'m', 'n'};
  static_assert(same<decltype(first(cs)), char>::value);
  checks.fail_if("first", (first(cs) != 'm') ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
