// CHECKS: f-result g-result h-result-1 h-result-0 k-result-4 k-result-negative-1 sizeof-arr x-v
#include "../coverage-checks.h"
// ζ s7 (#88), from the step's review: X<args>::member names a value, not a type, in a condition
// and in parentheses ([temp.res.general]/4); and as a template argument or array bound.
// EXIT: 0
template<int N> struct A { static constexpr int v = N * 2; };
template<class T> struct Tr { static constexpr bool big = sizeof(T) > 2; static constexpr int n = sizeof(T); };
template<class T> int f(T) { return (Tr<T>::n) - 3; }
template<class T> int g(T) { return (Tr<T>::n) ? 7 : 8; }
template<class T> int h(T) { while (Tr<T>::big) return 1; return 0; }
template<class T> int k(T) { if constexpr (Tr<T>::big) return Tr<T>::n; else return -Tr<T>::n; }
int arr[Tr<int>::n];
using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  using X = A<Tr<int>::n>;
  checks.check("f-result", bool(f(1) == 1));
  checks.check("g-result", bool(g(1) == 7));
  checks.check("h-result-1", bool(h(1) == 1));
  checks.check("h-result-0", bool(h('c') == 0));
  checks.check("k-result-4", bool(k(1) == 4));
  checks.check("k-result-negative-1", bool(k('c') == -1));
  checks.check("sizeof-arr", bool(sizeof(arr) == 16));
  checks.check("x-v", bool(X::v == 8));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
