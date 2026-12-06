// CHECKS: f-result sized s-1 s-1-2 v-value
#include "../coverage-checks.h"
// A type-constraint with template arguments, `C<A> auto`, constrains the invented parameter with
// `C<T, A>` ([dcl.spec.auto.general]/2, [temp.param]/4, #286); the constrained overload is more
// specialized ([temp.func.order]).
template <class T, class U> concept Same = __is_same(T, U);
template <class T, int N> concept SizeIs = sizeof(T) == N;

int f(Same<int> auto) { return 1; }
int f(auto) { return 2; }
int sized(SizeIs<(1 > 0) + 7> auto x) { return int(sizeof(x)); }

struct S {
  int g(Same<int> auto) const { return 1; }
  int g(auto) const { return 2; }
  S() = default;
  S(Same<char> auto) : n(1) {}
  int n = 0;
};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result", (f(1) != 1 || f(1L) != 2) ? true : false);
  checks.fail_if("sized", (sized(1.0) != 8 || sized(2L) != 8) ? true : false);
  checks.fail_if("s-1", (S().g(1) != 1 || S().g(1L) != 2) ? true : false);
  checks.fail_if("s-1-2", (S('c').n != 1) ? true : false);
  // The same placeholders for variables and a generic lambda's parameter ([dcl.spec.auto.general]).
  Same<long> auto v = 2L;
  const SizeIs<8> auto& r = v;
  auto lambda = [](Same<int> auto x) { return x; };
  checks.fail_if("v-value", (v + r + lambda(1) != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
// EXIT: 0
