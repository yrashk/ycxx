// CHECKS: h-result-1 h-result-1-2 h-result-1-3 r-result-1 r-result-1-2 p-result-1 p-result-2
// CHECKS: q-result-1 q-result-2
#include "../coverage-checks.h"
// ζ f1 (#88): a non-template function and a function template specialization with equally good
// conversion sequences: the non-template is better, whether it is declared before or after the
// template, and for value and reference parameters ([temp.over], [over.match.best]).
// EXIT: 0
int h(int) { return 1; }
template<class T>
int h(T) { return 2; }

template<class T>
int r(const T&) { return 2; }
int r(const int&) { return 1; }

template<class T>
int p(T*) { return 2; }
int p(char*) { return 1; }

struct S {
  int v;
};
template<class T>
int q(T&) { return 2; }
int q(S&) { return 1; }

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  int i = 0;
  checks.fail_if("h-result-1", (h(5) != 1) ? true : false);
  checks.fail_if("h-result-1-2", (h(i) != 1) ? true : false);
  const int ci = 1;
  checks.fail_if("h-result-1-3", (h(ci) != 1) ? true : false);
  checks.fail_if("r-result-1", (r(3) != 1) ? true : false);
  checks.fail_if("r-result-1-2", (r(i) != 1) ? true : false);
  char c = 'a';
  checks.fail_if("p-result-1", (p(&c) != 1) ? true : false);
  checks.fail_if("p-result-2", (p(&i) != 2) ? true : false);
  S s{1};
  checks.fail_if("q-result-1", (q(s) != 1) ? true : false);
  checks.fail_if("q-result-2", (q(i) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
