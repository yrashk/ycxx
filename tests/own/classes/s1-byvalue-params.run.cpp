// CHECKS: dot-23 dot-4 clobber b-a-0
#include "../coverage-checks.h"
// δ s1 stretch (#86): struct parameters by value are copies; changing the parameter does not
// change the argument; a braced list as an argument ([expr.call], [dcl.init.list]).
// EXIT: 0
struct Vec { int x; int y; };
struct Big { int a[5]; int n; };

int dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y; }

int clobber(Big b) {
  int s = 0;
  for (int i = 0; i < b.n; i++) { s += b.a[i]; b.a[i] = -1; }
  return s;
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Vec u = {2, 3};
  Vec v{4, 5};
  checks.fail_if("dot-23", (dot(u, v) != 23) ? true : false);
  checks.fail_if("dot-4", (dot({1, 0}, v) != 4) ? true : false);
  Big b = {{1, 2, 3, 4, 5}, 5};
  checks.fail_if("clobber", (clobber(b) != 15) ? true : false);
  checks.fail_if("b-a-0", (b.a[0] != 1 || b.a[4] != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
