// CHECKS: zero braced moved pair-0 sole overloaded from-list
#include "../coverage-checks.h"
// [dcl.init.list]/3.10: a reference initialized from a braced list other than one element binds
// a temporary of its referenced type list-initialized from the list, so `{}` value-initializes it.
// A call argument used to read a missing object (#329).
int sole(const int& r) { return r; }
int overloaded(const int& r) { return r; }
int overloaded(long, long) { return -1; }
double from_list(const double& d) { return d; }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  const int& zero = {};
  checks.fail_if("zero", (zero != 0) ? true : false);
  const int& braced{};
  checks.fail_if("braced", (braced != 0) ? true : false);
  int&& moved = {};
  checks.fail_if("moved", (moved != 0) ? true : false);
  const int (&pair)[2] = {4, 5};
  checks.fail_if("pair-0", (pair[0] + pair[1] != 9) ? true : false);
  checks.fail_if("sole", (sole({}) != 0 || sole({6}) != 6) ? true : false);
  checks.fail_if("overloaded", (overloaded({}) != 0 || overloaded({7}) != 7) ? true : false);
  checks.fail_if("from-list", (from_list({}) != 0.0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
