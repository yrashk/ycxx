// CHECKS: a-result-2 a-result-1 b-result c-result-2 c-result-1 d e
#include "../coverage-checks.h"
// ζ p4 (#88), from the step's review: partial ordering of templates with function parameter packs:
// a pack's pattern against every remaining argument, and a template without a trailing pack more
// specialized ([temp.deduct.partial]).
// EXIT: 0
template<class... Ts> int a(Ts...) { return 1; }
template<class... Ts> int a(Ts*...) { return 2; }
template<class T, class... Ts> int b(T, Ts...) { return 1; }
template<class T, class... Ts> int b(T*, Ts...) { return 2; }
template<class... Ts> int c(Ts...) { return 1; }
template<class T, class... Ts> int c(T, Ts...) { return 2; }
template<class T, class U> int d(T, U) { return 3; }
template<class... Ts> int d(Ts...) { return 1; }
template<class... Ts> int e(int, Ts...) { return 1; }
template<class... Ts> int e(Ts...) { return 2; }
using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  int x = 0;
  checks.fail_if("a-result-2", (a(&x, &x) != 2) ? true : false);
  checks.fail_if("a-result-1", (a(&x, 1) != 1) ? true : false);
  checks.fail_if("b-result", (b(&x, 1) != 2) ? true : false);
  checks.fail_if("c-result-2", (c(1, 2) != 2) ? true : false);
  checks.fail_if("c-result-1", (c() != 1) ? true : false);
  checks.fail_if("d", (d(1, 2) != 3) ? true : false);
  checks.fail_if("e", (e(1, 2) != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
