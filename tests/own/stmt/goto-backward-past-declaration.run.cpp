// CHECKS: backward constructed destroyed
#include "../coverage-checks.h"
// #337 (ι): jumping backward past an initialized automatic variable destroys it, and it is
// initialized again when its declaration is reached ([stmt.dcl]/2). The forward jump past a vacuous
// initialization is in goto-forward-past-vacuous.run.cpp.
// EXIT: 0
int constructed = 0;
int destroyed = 0;

struct Tracker {
  Tracker() { ++constructed; }
  ~Tracker() { ++destroyed; }
};

int backward() {
  int round = 0;
again:
  ++round;
  Tracker t;
  if (constructed != destroyed + 1) return 1;
  if (round < 3) goto again;
  return 0;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("backward", (backward() != 0) ? true : false);
  checks.fail_if("constructed", (constructed != 3) ? true : false);
  checks.fail_if("destroyed", (destroyed != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
