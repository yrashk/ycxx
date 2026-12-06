// CHECKS: f-result g-result
#include "../../coverage-checks.h"
// #297: partial ordering compares a pack-index-specifier through the unique type standing in for
// its pack ([temp.func.order]/3): the first `f` is more specialized than the second.
// EXIT: 0
template<class... T> int f(T...[0]*, T...) { return 1; }
template<class... T> int f(T...) { return 2; }
template<class A, class... T> int g(A*, T...[0]) { return 3; }
template<class A, class B> int g(A, B) { return 4; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int x = 0;
  checks.fail_if("f-result", (f(&x, 1) != 1 || f(1, 2) != 2) ? true : false);
  checks.fail_if("g-result", (g<int, char>(&x, 'c') != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
