// CHECKS: a-value b-value f-value
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `const auto& [a, b]` binds to the object as const: the names refer to its
// members and decltype gives the const-qualified member type ([dcl.struct.bind],
// [dcl.type.decltype]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

struct S {
  int a;
  long b;
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  S s{1, 2L};
  const auto& [a, b] = s;
  static_assert(same<decltype(a), const int>::value);
  static_assert(same<decltype(b), const long>::value);
  s.a = 11;
  checks.fail_if("a-value", (a != 11) ? true : false);
  checks.fail_if("b-value", (&b != &s.b) ? true : false);
  int arr[2] = {4, 5};
  const auto& [e, f] = arr;
  static_assert(same<decltype(e), const int>::value);
  arr[1] = 50;
  checks.fail_if("f-value", (f != 50) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
