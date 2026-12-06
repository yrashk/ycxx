// CHECKS: lvalue-template-member rvalue-template-member
#include "../coverage-checks.h"
// [dcl.fct], [over.match.funcs], [temp.mem]
// EXIT: 12
struct Select {
  template <class U>
  int f() & { return 1; }
  template <class U>
  int f() && { return 2; }
};

int main() {
  Select s;
  const int lvalue = s.f<int>();
  const int rvalue = Select{}.f<int>();
  ycxx_test::Checks<2> checks;
  checks.check("lvalue-template-member", lvalue == 1);
  checks.check("rvalue-template-member", rvalue == 2);
  checks.report();
  return checks.passed() ? lvalue * 10 + rvalue : 1;
}
