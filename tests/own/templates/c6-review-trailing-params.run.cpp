// CHECKS: f-result-1 f-result-2 g-result
#include "../coverage-checks.h"
// ζ c6 (#88), from the step's review: a trailing requires-clause may name the function's
// parameters ([dcl.decl]/4, [basic.scope.param]).
// EXIT: 0
template<class T> int f(T t) requires (sizeof(t) > 2) { return 1; }
template<class T> int f(T t) { return 2; }
template<class T> int g(T* p) requires requires { *p; } { return 1; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) { int x = 0; checks.check("f-result-1", bool(f(1L) == 1));
  checks.check("f-result-2", bool(f((char)1) == 2));
  checks.check("g-result", bool(g(&x) == 1));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
