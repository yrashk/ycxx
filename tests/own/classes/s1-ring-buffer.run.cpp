// CHECKS: g-head put-g put-g-2 take-1 take-2 put-g-3 g-data-0 s-value g-data-2
#include "../coverage-checks.h"
// δ s1 (#86): a ring buffer: an array member, indexing through `.` and `->`, a zero-initialized
// global of struct type ([class.mem], [expr.sub], [expr.ref], [basic.start.static]).
// EXIT: 0
struct Ring {
  int data[4];
  int head;
  int count;
};

Ring g;

bool put(Ring* r, int v) {
  if (r->count == 4) return false;
  r->data[(r->head + r->count) % 4] = v;
  r->count++;
  return true;
}

int take(Ring* r) {
  int v = r->data[r->head];
  r->head = (r->head + 1) % 4;
  r->count--;
  return v;
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  checks.fail_if("g-head", (g.head != 0 || g.count != 0 || g.data[3] != 0) ? true : false);
  for (int i = 1; i <= 4; i++)
    checks.fail_if("put-g", (!put(&g, i)) ? true : false);
  checks.fail_if("put-g-2", (put(&g, 5)) ? true : false);
  checks.fail_if("take-1", (take(&g) != 1) ? true : false);
  checks.fail_if("take-2", (take(&g) != 2) ? true : false);
  checks.fail_if("put-g-3", (!put(&g, 6)) ? true : false);
  checks.fail_if("g-data-0", (g.data[0] != 6) ? true : false);
  int s = 0;
  while (g.count > 0) s += take(&g);
  checks.fail_if("s-value", (s != 3 + 4 + 6) ? true : false);
  int* p = &g.data[1];
  p[1] = 42;
  checks.fail_if("g-data-2", (g.data[2] != 42) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
