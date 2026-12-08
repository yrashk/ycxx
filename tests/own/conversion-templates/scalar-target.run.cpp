// CHECKS: i-value l-value x-value q-value r-value z-value
#include "../coverage-checks.h"
// #340 item 3: a conversion function template converts to a non-class type ([over.match.conv]);
// the target's top-level cv-qualifiers are ignored, and a pointer target can be reached by a
// qualification conversion ([temp.deduct.conv]/3, /5.3).
// EXIT: 0
struct S {
  int n;
  template <class T> operator T() const { return T(n); }
};
struct P {
  int* p;
  template <class T> operator T*() const { return static_cast<T*>(p); }
};
template <class C> struct W {
  C c;
  template <class T> constexpr operator T() const { return T(c) * 2; }
};
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  S s{7};
  int i = s;
  const long l = s;
  double x = s;
  int k = 3;
  P p{&k};
  int* q = p;
  const int* r = p;
  W<short> w{5};
  long z = w;
  checks.check("i-value", bool(i == 7));
  checks.check("l-value", bool(l == 7));
  checks.check("x-value", bool(x == 7.0));
  checks.check("q-value", bool(q == &k));
  checks.check("r-value", bool(r == &k));
  checks.check("z-value", bool(z == 10));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
