// CHECKS: sum steps total constructed-destroyed seen constructed-4 destroyed
#include "../coverage-checks.h"
// #337 (ι): a declaration as the condition of a for statement ([stmt.for]/1, [stmt.pre]/4): it
// is initialized before each test, its name is in scope in the body, and a class object there is
// destroyed at the end of each iteration.
// EXIT: 0
int remaining = 4;
int h() { return remaining--; }

int constructed = 0;
int destroyed = 0;
struct Guard {
  int v;
  Guard(int x) : v(x) { ++constructed; }
  ~Guard() { ++destroyed; }
  explicit operator bool() const { return v > 0; }
};

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  int sum = 0;
  int steps = 0;
  for (; int x = h(); ++steps) {
    sum += x;
  }
  checks.fail_if("sum", (sum != 10) ? true : false);
  checks.fail_if("steps", (steps != 4) ? true : false);

  int total = 0;
  for (int i = 3; int left = i; --i) {
    total += left * 10;
  }
  checks.fail_if("total", (total != 60) ? true : false);

  int seen = 0;
  for (int i = 3; Guard g = Guard(i); --i) {
    checks.fail_if("constructed-destroyed", (constructed != destroyed + 1) ? true : false);
    seen += g.v;
  }
  checks.fail_if("seen", (seen != 6) ? true : false);
  checks.fail_if("constructed-4", (constructed != 4) ? true : false);
  checks.fail_if("destroyed", (destroyed != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
