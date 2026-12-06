// CHECKS: tick-11 tick-22
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a member function of a local class may use a static local
// variable of the enclosing function, which has static storage duration and is not a local
// entity ([class.local], [basic.def.odr], [basic.stc.static]).
int tick() {
  static int counter = 0;
  struct Bumper {
    static int bump() { return ++counter; }
    int bump_by(int n) const {
      counter += n;
      return counter;
    }
  };
  Bumper b;
  Bumper::bump();
  return b.bump_by(10);
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("tick-11", (tick() != 11) ? true : false);
  checks.fail_if("tick-22", (tick() != 22) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
