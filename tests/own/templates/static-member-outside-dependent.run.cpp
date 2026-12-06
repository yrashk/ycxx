// CHECKS: s-13 s-13-2 s-14
#include "../coverage-checks.h"
// #256: a definition outside the class with a dependent type or initializer. The rest of its
// declarator is in the class's scope, so its initializer names the class's members unqualified
// ([basic.scope.class], [class.static.data]/3); a const integral one initialized by a constant is
// usable in constant expressions ([expr.const]).
// EXIT: 0
template <class T> struct S {
  static constexpr int base = 10;
  static const int v;
  static T t;
  static const int w;
};
template <class T> const int S<T>::v = sizeof(T);
template <class T> T S<T>::t = T(base + 3);
template <class T> const int S<T>::w = base + v;
static_assert(S<int>::v == 4 && S<char>::v == 1);
static_assert(S<short>::w == 12);
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  S<double>::t += 0.5;
  checks.check("s-13", bool(S<long>::t == 13));
  checks.check("s-13-2", bool(S<double>::t == 13.5));
  checks.check("s-14", bool(S<int>::w == 14));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
