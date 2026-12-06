// CHECKS: f-result-12 f-result-0 h-result-21 h-result-0
#include "../coverage-checks.h"
// #1884 [temp.deduct.general]/8, example 9 of [temp.deduct.general]/10, [over.best.ics]/4
// An invalid trailing return type removes the template from the candidates. The remaining
// function is then viable through a converting constructor from another class.
struct X {};
struct Y {
  int made;
  Y(X) : made(1) {}
};

int g(int);
template <class T>
auto f(T t1, T t2) -> decltype(t1 + t2) { return 0; }  // X + X is invalid
int f(Y a, Y b) { return a.made + b.made + 10; }

template <class T>
auto h(T t) -> decltype(g(t)) { return 0; }  // g(X) is invalid
int h(Y y) { return y.made + 20; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  X x1, x2;
  checks.fail_if("f-result-12", (f(x1, x2) != 12) ? true : false);
  checks.fail_if("f-result-0", (f(3, 4) != 0) ? true : false);
  checks.fail_if("h-result-21", (h(x1) != 21) ? true : false);
  checks.fail_if("h-result-0", (h(5) != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
