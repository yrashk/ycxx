// CHECKS: qualified-specialization static-member-body member-template-default-argument
// CHECKS: explicit-default-override if-constexpr-selection nonstatic-member-body
#include "../coverage-checks.h"
// #340: a static data member template of a non-template class, named unqualified inside the
// class (a later static member's initializer, member function bodies, default arguments,
// `if constexpr`) and as `C::v<args>` from outside ([temp.mem], [temp.pre]/2,
// [class.static.data], [temp.inst]/7).
// EXIT: 0
struct C {
  template <class T> static constexpr T v = T(3);
  static constexpr int sum = v<int> + int(v<long>);
  static int body() { return v<int> * 2; }
  static int defaulted(int x = v<short>) { return x; }
  template <class T> static int pick() {
    if constexpr (v<T> == 3) return 1;
    else return 2;
  }
  int member() const { return v<int> + 1; }
};
static_assert(C::v<int> == 3);
static_assert(C::v<double> == 3.0);
static_assert(C::sum == 6);
int main() {
  C c;
  ycxx_test::Checks<6> checks;
  checks.check("qualified-specialization", C::v<int> == 3);
  checks.check("static-member-body", C::body() == 6);
  checks.check("member-template-default-argument", C::defaulted() == 3);
  checks.check("explicit-default-override", C::defaulted(10) == 10);
  checks.check("if-constexpr-selection", C::pick<int>() == 1);
  checks.check("nonstatic-member-body", c.member() == 4);
  checks.report();
  return checks.passed() ? 0 : 1;
}
