// CHECKS: x-value cp pk q-value
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `auto*` and `const auto*` deduce the pointee type from a pointer initializer
// ([dcl.spec.auto.general], [dcl.type.auto.deduct]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int x = 5;
  auto* p = &x;
  static_assert(same<decltype(p), int*>::value);
  *p = 6;
  checks.fail_if("x-value", (x != 6) ? true : false);
  const auto* cp = &x;
  static_assert(same<decltype(cp), const int*>::value);
  checks.fail_if("cp", (*cp != 6) ? true : false);
  const char k = 'k';
  auto* pk = &k;
  static_assert(same<decltype(pk), const char*>::value);
  checks.fail_if("pk", (*pk != 'k') ? true : false);
  auto q = &x;
  static_assert(same<decltype(q), int*>::value);
  int* const cpx = &x;
  auto q2 = cpx;
  static_assert(same<decltype(q2), int*>::value);
  auto* const pc = &x;
  static_assert(same<decltype(pc), int* const>::value);
  checks.fail_if("q-value", (q != q2 || pc != p) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
