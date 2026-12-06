// CHECKS: a-value arr-0 p-value
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `auto [a, b] = arr;` copies the array and binds each name to an element of
// the copy; the names have the element type ([dcl.struct.bind], [dcl.type.decltype]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int arr[2] = {3, 4};
  auto [a, b] = arr;
  static_assert(same<decltype(a), int>::value);
  checks.fail_if("a-value", (a != 3 || b != 4) ? true : false);
  a = 30;
  checks.fail_if("arr-0", (arr[0] != 3) ? true : false);
  char cs[3] = {'x', 'y', 'z'};
  auto [p, q, r] = cs;
  static_assert(same<decltype(r), char>::value);
  checks.fail_if("p-value", (p != 'x' || q != 'y' || r != 'z') ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
