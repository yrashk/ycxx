// CHECKS: g-result-6 g-result-3 g-result-a g-result-15 g-result-8-l pick-4 pick-8
#include "../coverage-checks.h"
// ι (#300): a function template's default argument whose type and value depend on the template
// parameter. With one argument, T is deduced from it alone and the default `T(5)` is
// instantiated for that T; a default that would be ill-formed for some T is instantiated only
// when a call uses it ([dcl.fct.default]/1, [temp.deduct.call]/1, [temp.inst]).
// EXIT: 0
template<class T> T g(T x, T y = T(5)) { return x + y; }

struct Num {
  int v;
  Num(int v) : v(v) {}
};
Num operator+(Num a, Num b) { return Num(a.v + b.v); }

struct NoValue {};

template<class T> int pick(T, int n = T::value) { return n; }  // NoValue has no `value`

struct HasValue { static constexpr int value = 8; };

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("g-result-6", (g(1) != 6) ? true : false);
  checks.fail_if("g-result-3", (g(1, 2) != 3) ? true : false);
  checks.fail_if("g-result-a", (g('a') != 'a' + 5) ? true : false);
  checks.fail_if("g-result-15", (g(Num(10)).v != 15) ? true : false);
  checks.fail_if("g-result-8-l", (g<long>(3) != 8L) ? true : false);
  checks.fail_if("pick-4", (pick(NoValue{}, 4) != 4) ? true : false);  // the default is not instantiated
  checks.fail_if("pick-8", (pick(HasValue{}) != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
