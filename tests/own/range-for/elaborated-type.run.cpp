// CHECKS: sum-16 sum-43
#include "../coverage-checks.h"
// ι (#298): an elaborated-type-specifier can name the element type in a for-range-declaration,
// with or without an init-statement ([stmt.pre], [stmt.ranged]/1, [dcl.type.elab]).
// EXIT: 0
struct Point {
  int x;
};

enum Step { first = 4, second = 7 };

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Point points[2] = {{2}, {3}};
  Step steps[2] = {first, second};
  int sum = 0;
  for (struct Point p : points) sum += p.x;
  for (enum Step s : steps) sum += s;
  checks.fail_if("sum-16", (sum != 16) ? true : false);

  sum = 0;
  for (int scale = 2; struct Point p : points) sum += scale * p.x;
  for (int scale = 3; enum Step s : steps) sum += scale * s;
  const int final_status = sum == 43 ? 0 : 2;
  checks.check("sum-43", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
