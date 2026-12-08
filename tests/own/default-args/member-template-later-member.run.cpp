// CHECKS: p-v p-g
#include "../coverage-checks.h"
// A default argument of a member function template of an ordinary class is a complete-class
// context ([class.mem.general], [temp.mem], [dcl.fct.default]): it names members declared
// later in the class.
// EXIT: 0
struct Plain {
  int v;
  template<class U> Plain(U, int x = sizeof(U) + bias) : v(x) {}
  template<class U> U g(U u, U d = U(later)) { return u + d; }

  static constexpr int bias = 30;
  static constexpr int later = 5;
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Plain p('c');
  checks.fail_if("p-v", (p.v != 31) ? true : false);
  checks.fail_if("p-g", (p.g(1) != 6 || p.g<long>(10) != 15L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
