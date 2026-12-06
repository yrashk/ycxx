// CHECKS: p-x-3 p-y p-x-7 area r-lo-x r-hi-x
#include "../coverage-checks.h"
// δ s1 (#86): struct definitions, `.` member access, nested members, reading and writing
// members, assigning a member of struct type ([class.mem], [expr.ref]).
// EXIT: 0
struct Point {
  int x;
  int y;
};

struct Rect {
  Point lo;
  Point hi;
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Point p;
  p.x = 3;
  p.y = 4;
  checks.fail_if("p-x-3", (p.x != 3) ? true : false);
  checks.fail_if("p-y", (p.y != 4) ? true : false);
  p.x += p.y;
  checks.fail_if("p-x-7", (p.x != 7) ? true : false);

  Rect r;
  r.lo.x = 1;
  r.lo.y = 2;
  r.hi.x = 11;
  r.hi.y = 7;
  int area = (r.hi.x - r.lo.x) * (r.hi.y - r.lo.y);
  checks.fail_if("area", (area != 50) ? true : false);

  r.lo = p;
  checks.fail_if("r-lo-x", (r.lo.x != 7 || r.lo.y != 4) ? true : false);
  ++r.hi.y;
  r.hi.x--;
  checks.fail_if("r-hi-x", (r.hi.x != 10 || r.hi.y != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
