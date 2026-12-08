// CHECKS: p-result-9 p-result-20 q-result c-result p-result-9-2 p-result-2
#include "../coverage-checks.h"
// ι (#313): the left operand of an assignment is the target of an overload set on the right
// ([over.over], [expr.assign]).
// EXIT: 0
int f(int x) { return x * 2; }
int f(long x) { return static_cast<int>(x) * 3; }
int f(char) { return 5; }

int g(int x) { return x - 1; }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int (*p)(int) = g;
  int (*q)(long) = nullptr;
  int (*c)(char) = 0;
  checks.fail_if("p-result-9", (p(10) != 9) ? true : false);
  p = f;
  checks.fail_if("p-result-20", (p(10) != 20) ? true : false);
  q = &f;
  checks.fail_if("q-result", (q(10) != 30) ? true : false);
  c = (f);
  checks.fail_if("c-result", (c('a') != 5) ? true : false);
  p = g;
  checks.fail_if("p-result-9-2", (p(10) != 9) ? true : false);
  p = &f;
  checks.fail_if("p-result-2", (p(1) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
