// CHECKS: d-use p-use holder-4 holder-0
#include "../coverage-checks.h"
// #1417 [dcl.decl.general], [basic.scope.param], [expr.prim.req], [over.match.viable]: a
// trailing requires-clause of a member function is in the scope of the function's parameters
// and may name them in unevaluated operands (`sizeof`, a requires-expression).
struct Doubler { int twice() const { return 2; } };
struct Plain {};

template<class T>
struct Holder {
  int use(const T& p) requires requires { p.twice(); } { return p.twice() * 10; }
  int use(const T& p) requires (!requires { p.twice(); }) && (sizeof(p) > 0) { return 1; }

  static int width(T p) requires (sizeof(p) == 4) { return 4; }
  static int width(T p) requires (sizeof(p) != 4) { return 0; }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Holder<Doubler> d;
  Holder<Plain> p;
  checks.fail_if("d-use", (d.use(Doubler{}) != 20) ? true : false);
  checks.fail_if("p-use", (p.use(Plain{}) != 1) ? true : false);
  checks.fail_if("holder-4", (Holder<int>::width(3) != 4) ? true : false);
  checks.fail_if("holder-0", (Holder<char>::width('c') != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
