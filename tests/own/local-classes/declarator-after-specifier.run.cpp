// CHECKS: g-a h-a k-a p-v
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a named local class whose class-specifier is followed by
// declarators declares the class and the objects at once; the name is usable afterwards in the
// block ([class.local], [class.pre], [dcl.dcl]).
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  struct G {
    int a;
    int b;
  } g{1, 2}, h{3, 4};
  checks.fail_if("g-a", (g.a + g.b != 3) ? true : false);
  checks.fail_if("h-a", (h.a * h.b != 12) ? true : false);
  G k = h;
  k.a = 10;
  checks.fail_if("k-a", (k.a + k.b != 14 || h.a != 3) ? true : false);
  struct G2 { int v; } arr[2]{{7}, {8}}, *p = &arr[1];
  checks.fail_if("p-v", (p->v != 8 || arr[0].v != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
