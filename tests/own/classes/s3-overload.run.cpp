// CHECKS: f-result-1 f-result-1-2 f-result-1-3 f-result-1-4 f-result-4 f-result-2 f-result-3
// CHECKS: f-result-2-2 g-result-10 g-result-11 h-result-20 h-result-21 k-result-31 k-result-30
#include "../coverage-checks.h"
// δ s3 (#86): overload resolution between ordinary functions by exact match, by integral
// promotion over integral conversion, by qualification adjustment, and by arity
// ([over.match.best], [over.ics.rank], [conv.prom]).
// EXIT: 0
int f(int) { return 1; }
int f(long) { return 2; }
int f(unsigned) { return 3; }
int f(char) { return 4; }

int g(long) { return 10; }
int g(long, int) { return 11; }

int h(int*) { return 20; }
int h(const int*) { return 21; }

int k(bool) { return 30; }
int k(int*) { return 31; }

using Coverage = ycxx_test::Checks<14>;

static int exercise(Coverage& checks) {
  short s = 1;
  unsigned char uc = 2;
  bool b = false;
  long l = 3;
  checks.fail_if("f-result-1", (f(0) != 1) ? true : false);
  checks.fail_if("f-result-1-2", (f(s) != 1) ? true : false);   // short -> int is a promotion
  checks.fail_if("f-result-1-3", (f(uc) != 1) ? true : false);  // unsigned char -> int is a promotion
  checks.fail_if("f-result-1-4", (f(b) != 1) ? true : false);   // bool -> int is a promotion
  checks.fail_if("f-result-4", (f('x') != 4) ? true : false);
  checks.fail_if("f-result-2", (f(l) != 2) ? true : false);
  checks.fail_if("f-result-3", (f(5u) != 3) ? true : false);
  checks.fail_if("f-result-2-2", (f(5L) != 2) ? true : false);

  checks.fail_if("g-result-10", (g(1) != 10) ? true : false);
  checks.fail_if("g-result-11", (g(1, 2) != 11) ? true : false);

  int x = 0;
  const int cx = 0;
  checks.fail_if("h-result-20", (h(&x) != 20) ? true : false);
  checks.fail_if("h-result-21", (h(&cx) != 21) ? true : false);

  checks.fail_if("k-result-31", (k(&x) != 31) ? true : false);
  checks.fail_if("k-result-30", (k(true) != 30) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
