// CHECKS: g0 g1 g2 g3 f-result-123 f-result-423 f-result-453 f-result-456 h-result-12 h-result-8
// CHECKS: h-result-2
#include "../coverage-checks.h"
// ι (#300): later declarations add default arguments to a function. After each declaration the
// call may omit what the defaults known so far cover; f's definition adds none and keeps them
// all, h's adds the last one. A default may precede a parameter without one in the same
// declaration when an earlier declaration gave that parameter its default ([dcl.fct.default]/4).
// EXIT: 0
int f(int a, int b, int c);
int g0() { return f(1, 2, 3); }

int f(int a, int b, int c = 3);
int g1() { return f(1, 2); }

int f(int a, int b = 2, int c);
int g2() { return f(1); }

int f(int a = 1, int b, int c);
int g3() { return f(); }

int f(int a, int b, int c) { return a * 100 + b * 10 + c; }

int h(int x, int y = 7);
int h(int x = 5, int y) { return x + y; }  // the definition adds the last default

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  checks.fail_if("g0", (g0() != 123) ? true : false);
  checks.fail_if("g1", (g1() != 123) ? true : false);
  checks.fail_if("g2", (g2() != 123) ? true : false);
  checks.fail_if("g3", (g3() != 123) ? true : false);
  checks.fail_if("f-result-123", (f() != 123) ? true : false);
  checks.fail_if("f-result-423", (f(4) != 423) ? true : false);
  checks.fail_if("f-result-453", (f(4, 5) != 453) ? true : false);
  checks.fail_if("f-result-456", (f(4, 5, 6) != 456) ? true : false);
  checks.fail_if("h-result-12", (h() != 12) ? true : false);
  checks.fail_if("h-result-8", (h(1) != 8) ? true : false);
  checks.fail_if("h-result-2", (h(1, 1) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
