// CHECKS: p-a q-a r-a
#include "../coverage-checks.h"
// Delegation in a class template: a target named by the template-id `P<T>`, a braced
// initializer, a pack expansion among the arguments and a constructor template as the target
// ([class.base.init]/1, /6, [temp.local]/1, [temp.variadic]). #1139.
template <class... Ts>
struct tag {};

template <class T>
struct P {
    T a, b;
    int n;
    template <class... U>
    P(tag<U...>, T x, T y) : a(x), b(y), n(sizeof...(U)) {}
    P(T x) : P<T>(tag<int, int>{}, x, x + 1) {}
    P() : P{tag<>{}, T(5), T(6)} {}
    template <class... U>
    P(int, U... u) : P(tag<U...>{}, u...) {}
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    P<int> p(3);
    checks.fail_if("p-a", (p.a != 3 || p.b != 4 || p.n != 2) ? true : false);
    P<long> q;
    checks.fail_if("q-a", (q.a != 5 || q.b != 6 || q.n != 0) ? true : false);
    P<int> r(0, 7, 8);
    checks.fail_if("r-a", (r.a != 7 || r.b != 8 || r.n != 2) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
