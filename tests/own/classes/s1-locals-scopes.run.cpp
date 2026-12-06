// CHECKS: len k-total global-count global-total s-count
#include "../coverage-checks.h"
// δ s1 (#86): a local class, struct locals in loops, a const struct, a global aggregate with an
// initializer, members of unsigned, long, char and bool type ([class.local], [dcl.init.aggr],
// [basic.start.static]).
// EXIT: 0
struct Stats { unsigned count; long total; char tag; bool ok; };

Stats global = {2, 30, 'g', true};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  struct Local { int lo; int hi; };
  Local ranges[3] = {{0, 4}, {10, 13}, {20, 21}};
  int len = 0;
  for (int i = 0; i < 3; i++) {
    Local r = ranges[i];
    len += r.hi - r.lo;
  }
  checks.fail_if("len", (len != 8) ? true : false);
  const Stats k = {1, 5, 'k', false};
  checks.fail_if("k-total", (k.total != 5 || k.ok) ? true : false);
  checks.fail_if("global-count", (global.count != 2u || global.tag != 'g' || !global.ok) ? true : false);
  global.total += k.total;
  checks.fail_if("global-total", (global.total != 35) ? true : false);
  Stats s = global;
  s.count = s.count - 3;  // unsigned arithmetic wraps ([basic.fundamental])
  checks.fail_if("s-count", (s.count != 4294967295u) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
