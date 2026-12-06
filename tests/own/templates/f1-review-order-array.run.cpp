// CHECKS: f-result-2 f-result-1
#include "../coverage-checks.h"
// ζ f1 (#88), from the step's review: partial ordering with a non-type parameter deduced from
// an array bound: f(int(&)[N]) is more specialized than f(T(&)[N]) ([temp.func.order],
// [temp.deduct.type]/8).
// EXIT: 0
template<class T, int N> int f(T (&)[N]) { return 1; }
template<int N> int f(int (&)[N]) { return 2; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int a[3];
  char c[2];
  checks.fail_if("f-result-2", (f(a) != 2) ? true : false);
  checks.fail_if("f-result-1", (f(c) != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
