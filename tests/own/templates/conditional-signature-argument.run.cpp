// CHECKS: pick-1 pick-2
#include "../coverage-checks.h"
// [temp.arg.nontype], [expr.cond], [temp.over.link]: a function template whose signature has a
// value-dependent conditional template argument; each specialization is its own function, mangled
// `X qu <condition> <then> <else> E` (Itanium C++ ABI §5.1.6), as GCC writes it (#1781).
// EXIT: 0
template <class T> concept Four = sizeof(T) == 4;
template <class T, int k> struct S { int v = k; };
template <class T> S<T, Four<T> ? 1 : 2> pick(T) { return {}; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("pick-1", bool(pick(1).v == 1));
  checks.check("pick-2", bool(pick('c').v == 2));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
