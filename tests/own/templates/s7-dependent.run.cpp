// CHECKS: g-result-1 g-result-2 a-size
#include "../coverage-checks.h"
// ζ s7 (#88): a const static data member of the current instantiation is value-dependent in the
// template ([temp.dep.constexpr]/2.3); partial specializations and constraints read the value of
// each specialization's.
// EXIT: 0
template<class T> struct P { static constexpr int v = 0; };
template<class T> struct P<T*> { static constexpr int v = 1 + P<T>::v; };
template<class T> struct A { static constexpr int N = sizeof(T) / sizeof(char); int size() const { return N; } };
template<class T> struct B { static constexpr bool ok = __is_same(T, int); };
template<class T> requires B<T>::ok int g(T) { return 1; }
template<class T> int g(T) { return 2; }
static_assert(P<int**>::v == 2 && P<int>::v == 0);
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) { A<short> a; checks.check("g-result-1", bool(g(1) == 1));
  checks.check("g-result-2", bool(g('c') == 2));
  checks.check("a-size", bool(a.size() == 2));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
