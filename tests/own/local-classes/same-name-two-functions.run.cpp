// CHECKS: one-11 two one-1016
#include "../coverage-checks.h"
// Local classes (#117), spec-only: two functions each define a local class named Item; each name is
// scoped to its own block, so the two are distinct classes with different members
// ([class.local], [basic.scope.block]).
int one() {
  struct Item {
    int a;
    int get() const { return a + 1; }
  };
  Item i{10};
  return i.get();
}

int two() {
  struct Item {
    long a[4];
    int get() const { return static_cast<int>(a[0] + a[3]) + 1000; }
  };
  Item i{{1, 2, 3, 4}};
  if (sizeof(Item) != 4 * sizeof(long)) return -1;
  return i.get();
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("one-11", (one() != 11) ? true : false);
  checks.fail_if("two", (two() != 1005) ? true : false);
  checks.fail_if("one-1016", (one() + two() != 1016) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
