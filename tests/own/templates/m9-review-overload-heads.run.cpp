// CHECKS: byte-sized-requires larger-type-requires constrained-template-head
// CHECKS: unconstrained-template-head type-template-parameter value-template-parameter
// CHECKS: ordinary-member-overload explicit-template-overload
#include "../coverage-checks.h"
// ζ m9 (#88, #314), from the step's review: members overload on template-ness, template-head and constraints
// ([temp.over.link]/4-6, [over.load]).
// EXIT: 0
template<class T> concept Small = sizeof(T) == 1;
struct S {
  template<class T> requires (sizeof(T) == 1) int f(T) { return 1; }
  template<class T> requires (sizeof(T) > 1) int f(T) { return 2; }
  template<Small T> int g(T) { return 3; }
  template<class T> int g(T) { return 4; }
  template<class T> int h(int) { return 5; }
  template<int N> int h(int) { return 6; }
  int k(int) { return 7; }
  template<class T> int k(int) { return 8; }
};
int main() {
  S s;
  ycxx_test::Checks<8> checks;
  checks.check("byte-sized-requires", s.f('c') == 1);
  checks.check("larger-type-requires", s.f(1) == 2);
  checks.check("constrained-template-head", s.g('c') == 3);
  checks.check("unconstrained-template-head", s.g(1) == 4);
  checks.check("type-template-parameter", s.h<int>(0) == 5);
  checks.check("value-template-parameter", s.h<3>(0) == 6);
  checks.check("ordinary-member-overload", s.k(0) == 7);
  checks.check("explicit-template-overload", s.k<int>(0) == 8);
  checks.report();
  return checks.passed() ? 0 : 1;
}
