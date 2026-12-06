// CHECKS: x-value p-x-7 p-x-8 mx
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: binding to a class with public non-static data members names them in
// declaration order; `auto` copies the object, `auto&` refers to it ([dcl.struct.bind]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

struct P {
  int x;
  char c;
  long l;
};

P make() { return P{1, 'b', 3L}; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  P p{7, 'a', 9L};
  auto [x, c, l] = p;
  static_assert(same<decltype(x), int>::value);
  static_assert(same<decltype(c), char>::value);
  static_assert(same<decltype(l), long>::value);
  checks.fail_if("x-value", (x != 7 || c != 'a' || l != 9) ? true : false);
  x = 70;
  checks.fail_if("p-x-7", (p.x != 7) ? true : false);
  auto& [rx, rc, rl] = p;
  rx = 8;
  rl = 90L;
  checks.fail_if("p-x-8", (p.x != 8 || p.l != 90) ? true : false);
  auto [mx, mc, ml] = make();
  checks.fail_if("mx", (mx != 1 || mc != 'b' || ml != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
