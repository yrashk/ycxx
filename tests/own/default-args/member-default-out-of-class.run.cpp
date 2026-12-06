// CHECKS: p-scaled c-scaled c-combined counter-weight
#include "../coverage-checks.h"
// ι (#300): the out-of-class definition of a member function of a non-template class may add a
// default argument, which calls after it use ([dcl.fct.default]/6).
// EXIT: 0
struct Counter {
  static constexpr int base_weight = 11;
  int value = 5;
  int scaled(int a, int b);
  int combined(int a, int b = 7);
  static int weight(int n);
};

int Counter::scaled(int a, int b = 2) { return a * b + value; }
int Counter::combined(int a = 3, int b) { return a * 10 + b; }
int Counter::weight(int n = base_weight) { return n; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Counter c;
  Counter* p = &c;
  checks.fail_if("p-scaled", (p->scaled(5) != 15) ? true : false);
  checks.fail_if("c-scaled", (c.scaled(5, 3) != 20) ? true : false);
  checks.fail_if("c-combined", (c.combined() != 37 || c.combined(8) != 87) ? true : false);
  checks.fail_if("counter-weight", ((Counter::weight)() != 11) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
