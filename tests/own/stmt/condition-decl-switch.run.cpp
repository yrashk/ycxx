// CHECKS: dispatch-3 dispatch-6 dispatch-negative-10 on-enum-1 on-enum-2
#include "../coverage-checks.h"
// #337 (ι): a declaration as the condition of a switch ([stmt.switch]/1, /3, [stmt.pre]/4): the
// switch is on its value, and the name is in scope throughout the switch body.
// EXIT: 0
int g(int v) { return v * 2; }

int dispatch(int v) {
  switch (int k = g(v)) {
    case 2: return k + 1;
    case 4: return k + 2;
    default: return -k;
  }
}

enum class Kind { Small, Large };
Kind kind_of(int v) { return v < 10 ? Kind::Small : Kind::Large; }

int on_enum(int v) {
  switch (Kind k = kind_of(v)) {
    case Kind::Small:
      return k == Kind::Small ? 1 : 100;
    case Kind::Large:
      return 2;
  }
  return 0;
}

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("dispatch-3", (dispatch(1) != 3) ? true : false);
  checks.fail_if("dispatch-6", (dispatch(2) != 6) ? true : false);
  checks.fail_if("dispatch-negative-10", (dispatch(5) != -10) ? true : false);
  checks.fail_if("on-enum-1", (on_enum(3) != 1) ? true : false);
  checks.fail_if("on-enum-2", (on_enum(30) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
