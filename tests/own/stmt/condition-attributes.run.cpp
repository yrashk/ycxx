// CHECKS: f-result-2 f-result-1
#include "../coverage-checks.h"
// #337 (ι, review): a declaration in a condition or an init-statement may begin with an
// attribute-specifier-seq ([stmt.pre]/1, [dcl.pre]/5).
// EXIT: 0
int f(int v) {
  if ([[maybe_unused]] int x = v) return 1;
  switch ([[maybe_unused]] int y = v; v) { case 0: break; }
  int s = 0;
  for ([[maybe_unused]] int i = 0; i < 3; ++i) s += i;
  return s == 3 ? 2 : 3;
}
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("f-result-2", bool(f(0) == 2));
  checks.check("f-result-1", bool(f(1) == 1));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
