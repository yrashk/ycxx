// CHECKS: f-result-10 f-result-3
#include "../coverage-checks.h"
// #337 (ι, review): a discarded `if constexpr` branch that is a labeled statement is skipped whole
// in an instantiation ([stmt.if]/2, [stmt.label]).
// EXIT: 0
template <int N> int f() {
  int r = 0;
  if constexpr (N == 0) L: { r += 1; r += 2; } else r += 10;
  return r;
}
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("f-result-10", bool(f<1>() == 10));
  checks.check("f-result-3", bool(f<0>() == 3));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
