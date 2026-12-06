// CHECKS: p-x-4 q-x add b-a-0 fill p-x-0
#include "../coverage-checks.h"
// δ s1 stretch (#86): struct return values by value, returning a braced list, member access on
// a returned prvalue, nested calls ([stmt.return], [expr.call], [expr.ref]).
// EXIT: 0
struct Vec { int x; int y; };
struct Big { long a[6]; };

Vec add(Vec a, Vec b) { return {a.x + b.x, a.y + b.y}; }
Vec scale(Vec a, int k) { Vec r = a; r.x *= k; r.y *= k; return r; }

Big fill(long start) {
  Big b;
  for (int i = 0; i < 6; i++) b.a[i] = start + i;
  return b;
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Vec p = add({1, 2}, {3, 4});
  checks.fail_if("p-x-4", (p.x != 4 || p.y != 6) ? true : false);
  Vec q = scale(add(p, p), 3);
  checks.fail_if("q-x", (q.x != 24 || q.y != 36) ? true : false);
  checks.fail_if("add", (add(q, p).y != 42) ? true : false);
  Big b = fill(10);
  checks.fail_if("b-a-0", (b.a[0] != 10 || b.a[5] != 15) ? true : false);
  checks.fail_if("fill", (fill(100).a[3] != 103) ? true : false);
  p = add(p, {-4, -6});
  checks.fail_if("p-x-0", (p.x != 0 || p.y != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
