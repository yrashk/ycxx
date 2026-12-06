// CHECKS: f-result g-result-10 g-result-20 h-result-100 h-result-200 h-result-200-2 k-result-5
// CHECKS: k-result-10
#include "../coverage-checks.h"
// ι (#300): overload resolution with default arguments. A function with more parameters than
// arguments is viable only when the extra parameters have defaults, and only the parameters
// that receive arguments take part in ranking ([over.match.viable]/2, [over.match.best],
// [dcl.fct.default]/1).
// EXIT: 0
int f(int) { return 1; }
int f(int, int = 0) { return 2; }

int g(int, int = 1) { return 10; }
int g(long) { return 20; }

int h(const char*) { return 100; }
int h(int, char = 'c', bool = true) { return 200; }  // one argument: viable by its defaults

int k(int a, int b) { return a + b; }
int k(long a, int b = 5) { return static_cast<int>(a) * b; }

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result", (f(1, 2) != 2) ? true : false);  // only the two-parameter f is viable
  checks.fail_if("g-result-10", (g(1) != 10) ? true : false);    // an exact match for the one argument; the default is not ranked
  checks.fail_if("g-result-20", (g(1L) != 20) ? true : false);
  checks.fail_if("h-result-100", (h("x") != 100) ? true : false);
  checks.fail_if("h-result-200", (h(3) != 200) ? true : false);
  checks.fail_if("h-result-200-2", (h(3, 'a') != 200) ? true : false);
  checks.fail_if("k-result-5", (k(2, 3) != 5) ? true : false);
  checks.fail_if("k-result-10", (k(2) != 10) ? true : false);    // only k(long, int = 5) takes one argument
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
