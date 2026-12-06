// CHECKS: sum bump-10 bump-11 bump-11-2 bump-bump bump-12 point-3 point-point
#include "../coverage-checks.h"
// ι (#291): static block variables with constant initializers are constant-initialized as part
// of static initialization ([basic.start.static]/2, /3), so they hold their values even when
// control has never passed through their declarations. A goto may jump past a static block
// variable's declaration ([stmt.dcl]/2 forbids that only for automatic variables). A static
// block variable without an initializer is zero-initialized ([basic.start.static]/2).
// EXIT: 0
int sum(bool skip) {
  if (skip) goto use;
  return -1;
  static int a[3] = {1, 2, 3};
  static const int k = 42;
  static constexpr int c = 7 * 6;
  static int z;
  static int zs[4];
use:
  return a[0] + a[1] + a[2] + k + c + z + zs[0] + zs[3];
}

struct P {
  int x;
  int y;
};

int* bump(bool skip) {
  if (skip) goto out;
  {
  }
  static int counter = 10;
  ++counter;
out:
  return &counter;
}

const P* point() {
  static const P p = {3, 4};
  return &p;
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  // The declarations in sum() are never reached; the values are already there.
  checks.fail_if("sum", (sum(true) != 1 + 2 + 3 + 42 + 42) ? true : false);
  checks.fail_if("bump-10", (*bump(true) != 10) ? true : false);
  checks.fail_if("bump-11", (*bump(false) != 11) ? true : false);
  checks.fail_if("bump-11-2", (*bump(true) != 11) ? true : false);
  checks.fail_if("bump-bump", (bump(true) != bump(true)) ? true : false);
  checks.fail_if("bump-12", (*bump(false) != 12) ? true : false);
  checks.fail_if("point-3", (point()->x != 3 || point()->y != 4) ? true : false);
  checks.fail_if("point-point", (point() != point()) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
