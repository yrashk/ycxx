// CHECKS: s-6 s-long
#include "../coverage-checks.h"
// #340: a static data member template of a class template defined outside the class, after both
// template-heads ([temp.mem]/1, [class.static.data]/3).
// EXIT: 0
template <class C> struct S {
  template <class T> static const bool v;
  template <class T> static int n;
};
template <class C> template <class T> const bool S<C>::v = sizeof(T) < sizeof(C);
template <class C> template <class T> int S<C>::n = sizeof(T) + sizeof(C);
static_assert(S<long>::v<int> && !S<int>::v<long>);
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  S<int>::n<char> += 1;
  checks.check("s-6", bool(S<int>::n<char> == 6));
  checks.check("s-long", bool(S<long>::v<char>));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
