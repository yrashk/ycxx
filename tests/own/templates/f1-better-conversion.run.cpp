// CHECKS: h-result-2 h-result-2-2 h-result-2-3 h-result-2-4 k-result-2 k-result-1 m-result-2
// CHECKS: m-result-1 q-result-2 q-result-1
#include "../coverage-checks.h"
// ζ f1 (#88): a function template specialization with a better conversion sequence beats a
// non-template: an exact match over a promotion, over a conversion, over a qualification
// conversion, and a direct reference binding over a temporary ([temp.over], [over.match.best],
// [over.ics.rank]).
// EXIT: 0
int h(int) { return 1; }
template<class T>
int h(T) { return 2; }

int k(long) { return 1; }
template<class T>
int k(T) { return 2; }

int m(const int&) { return 1; }
template<class T>
int m(const T&) { return 2; }

int q(const int*) { return 1; }
template<class T>
int q(T*) { return 2; }

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  checks.fail_if("h-result-2", (h('c') != 2) ? true : false);
  checks.fail_if("h-result-2-2", (h(true) != 2) ? true : false);
  checks.fail_if("h-result-2-3", (h(5L) != 2) ? true : false);
  short s = 4;
  checks.fail_if("h-result-2-4", (h(s) != 2) ? true : false);
  checks.fail_if("k-result-2", (k(5) != 2) ? true : false);
  checks.fail_if("k-result-1", (k(5L) != 1) ? true : false);
  checks.fail_if("m-result-2", (m('a') != 2) ? true : false);
  checks.fail_if("m-result-1", (m(1) != 1) ? true : false);
  int i = 0;
  const int ci = 0;
  checks.fail_if("q-result-2", (q(&i) != 2) ? true : false);
  checks.fail_if("q-result-1", (q(&ci) != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
