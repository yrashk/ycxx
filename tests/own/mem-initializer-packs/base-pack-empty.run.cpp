// CHECKS: d-member one-v
#include "../coverage-checks.h"
// #1400: a base pack's mem-initializer pack expansion `Bs(x)...` with an empty pack expands to
// no mem-initializer at all ([class.base.init], [temp.variadic]), beside an ordinary member
// initializer.
// EXIT: 0
struct Counted { int v; Counted() : v(77) {} Counted(int x) : v(x) {} };
template<class... Bs> struct D : Bs... {
  int member;
  D(int x) : Bs(x)..., member(x) {}
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  D<> d(3);
  checks.fail_if("d-member", (d.member != 3) ? true : false);
  D<Counted> one(4);
  checks.fail_if("one-v", (one.v != 4 || one.member != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
