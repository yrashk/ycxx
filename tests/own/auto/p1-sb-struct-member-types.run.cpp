// CHECKS: g-value arr-1 x-arr-0
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: decltype of a structured binding is the member's declared type, also for an
// array member and a reference member ([dcl.struct.bind], [dcl.type.decltype]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

int g = 3;
struct R {
  int& r;
  int arr[2];
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  R x{g, {7, 8}};
  auto& [r, arr] = x;
  static_assert(same<decltype(r), int&>::value);
  static_assert(same<decltype(arr), int[2]>::value);
  r = 4;
  checks.fail_if("g-value", (g != 4) ? true : false);
  checks.fail_if("arr-1", (arr[1] != 8) ? true : false);
  arr[0] = 70;
  checks.fail_if("x-arr-0", (x.arr[0] != 70) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
