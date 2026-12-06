// CHECKS: int-identity char-identity char-return-type long-return-type pointer-parameter
// CHECKS: pointer-return-type int-array-bound char-array-bound
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a lambda with a template-parameter-list has a function call operator
// template with those template parameters; T is deduced from each call's argument
// ([expr.prim.lambda.general], [expr.prim.lambda.closure], [temp.deduct.call]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<8>;

int exercise(Coverage& checks) {
  auto id = []<class T>(T x) { return x; };
  checks.check("int-identity", !(id(5) != 5));
  checks.check("char-identity", !(id('q') != 'q'));
  checks.check("char-return-type", !(!same<decltype(id('q')), char>::value));
  checks.check("long-return-type", !(!same<decltype(id(5L)), long>::value));
  auto ptr = []<typename T>(T* p) { return *p; };
  int i = 11;
  char c = 'x';
  checks.check("pointer-parameter", !(ptr(&i) != 11 || ptr(&c) != 'x'));
  checks.check("pointer-return-type", !(!same<decltype(ptr(&c)), char>::value));
  auto size = []<class T, int N>(T (&a)[N]) { return N * 100 + static_cast<int>(sizeof(T)); };
  int a3[3] = {};
  char a5[5] = {};
  checks.check("int-array-bound", !(size(a3) != 300 + static_cast<int>(sizeof(int))));
  checks.check("char-array-bound", !(size(a5) != 501));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
