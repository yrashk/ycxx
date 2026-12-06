// CHECKS: u-2 u-1 u-2-2 v-result-2 v-result-1 w-result-2 w-result-1
#include "../coverage-checks.h"
// ζ f1 (#88): partial ordering over several parameters: u(T, T) is more specialized than
// u(T, U); v(T, int) than v(T, U); w(T*, T*) than w(T*, U*); when deduction fails for the more
// specialized template, the other is used ([temp.func.order], [temp.deduct.partial],
// [temp.deduct.call]).
// EXIT: 0
template<class T, class U>
int u(T, U) { return 1; }
template<class T>
int u(T, T) { return 2; }

template<class T, class U>
int v(T, U) { return 1; }
template<class T>
int v(T, int) { return 2; }

template<class T, class U>
int w(T*, U*) { return 1; }
template<class T>
int w(T*, T*) { return 2; }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  int i = 0;
  int j = 0;
  char c = 0;
  checks.fail_if("u-2", (u(1, 2) != 2) ? true : false);
  checks.fail_if("u-1", (u(1, 'c') != 1) ? true : false);
  checks.fail_if("u-2-2", (u('a', 'b') != 2) ? true : false);
  checks.fail_if("v-result-2", (v(1L, 2) != 2) ? true : false);
  checks.fail_if("v-result-1", (v(1L, 2L) != 1) ? true : false);
  checks.fail_if("w-result-2", (w(&i, &j) != 2) ? true : false);
  checks.fail_if("w-result-1", (w(&i, &c) != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
