// CHECKS: d-f-5 d-f-2
#include "../coverage-checks.h"
// A derived member template hides a using-declared base member template only if their
// template-heads are equivalent ([namespace.udecl]/11, [basic.scope.scope]/4, [temp.over.link]) (#1150).
// XFAIL: clang hides the base template by name and rejects d.f<5>()
struct B { template <int N> int f() { return N; } };
struct D : B { using B::f; template <class T> int f() { return 2; } };
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  D d;
  checks.check("d-f-5", bool(d.f<5>() == 5));
  checks.check("d-f-2", bool(d.f<int>() == 2));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
