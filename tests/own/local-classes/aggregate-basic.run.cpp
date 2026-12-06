// CHECKS: p-x q-x sum sizeof-arr arr-1-x
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a class defined in main is a local class; it is an aggregate,
// list-initialized member by member, also as array elements ([class.local], [dcl.init.aggr]).
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  struct P {
    int x;
    int y;
  };
  P p{3, 4};
  checks.fail_if("p-x", (p.x != 3 || p.y != 4) ? true : false);
  P q = {5};
  checks.fail_if("q-x", (q.x != 5 || q.y != 0) ? true : false);
  P arr[3] = {{1, 2}, {3, 4}, {5, 6}};
  int sum = 0;
  for (int i = 0; i < 3; ++i) sum += arr[i].x * arr[i].y;
  checks.fail_if("sum", (sum != 2 + 12 + 30) ? true : false);
  checks.fail_if("sizeof-arr", (sizeof(arr) != 3 * sizeof(P)) ? true : false);
  arr[1] = p;
  checks.fail_if("arr-1-x", (arr[1].x != 3 || arr[1].y != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
