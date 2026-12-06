// CHECKS: qualified-static-member qualified-member-of-specialization
// CHECKS: unqualified-member-templates qualified-namespace-template
// CHECKS: nondependent-template-keyword dependent-template-keyword
#include "../coverage-checks.h"
// ζ m9 (#88, #314), from the step's review: explicit template arguments after S::f, N::f, an unqualified member template,
// and S::template f / X::template f ([temp.arg.explicit], [temp.names]/3).
// EXIT: 0
namespace N { template<class T> int nf(T) { return 1; } }
struct S {
  template<class T> static int st(T) { return int(sizeof(T)); }
  template<class T> int f(T) { return 2; }
  int g() { return f<int>(1) + st<char>(1); }
};
template<class V> struct W { template<class T> static int mk(T) { return int(sizeof(T)); } };
template<class X> int dep() { return X::template st<long>(1); }
int main() {
  S s;
  ycxx_test::Checks<6> checks;
  checks.check("qualified-static-member", S::st<long>(1) == int(sizeof(long)));
  checks.check("qualified-member-of-specialization", W<int>::mk<short>(1) == int(sizeof(short)));
  checks.check("unqualified-member-templates", s.g() == 3);
  checks.check("qualified-namespace-template", N::nf<long>(1) == 1);
  checks.check("nondependent-template-keyword", S::template st<char>(1) == 1);
  checks.check("dependent-template-keyword", dep<S>() == int(sizeof(long)));
  checks.report();
  return checks.passed() ? 0 : 1;
}
