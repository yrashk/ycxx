// CHECKS: rows grid-0-0 sum sx pts-0-x pts-1-y
#include "../coverage-checks.h"
// ι (#298): range-based for over a two-dimensional array (the outer loop variable is a reference
// to a row, itself an array) and over an array of class objects, read by const reference and
// modified through a reference ([stmt.ranged]/1, [dcl.array]).
// EXIT: 0
struct Point {
  int x;
  int y;
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int grid[2][3] = {{1, 2, 3}, {4, 5, 6}};
  int sum = 0;
  int rows = 0;
  for (auto& row : grid) {
    ++rows;
    for (int x : row) sum += x;
  }
  checks.fail_if("rows", (rows != 2 || sum != 21) ? true : false);

  for (int (&row)[3] : grid)
    for (int& x : row) x *= 10;
  checks.fail_if("grid-0-0", (grid[0][0] != 10 || grid[1][2] != 60) ? true : false);

  sum = 0;
  for (const auto& row : grid)
    for (const auto& x : row) sum += x;
  checks.fail_if("sum", (sum != 210) ? true : false);

  Point pts[3] = {{1, 2}, {3, 4}, {5, 6}};
  int sx = 0;
  int sy = 0;
  for (const Point& p : pts) {
    sx += p.x;
    sy += p.y;
  }
  checks.fail_if("sx", (sx != 9 || sy != 12) ? true : false);

  for (Point& p : pts) p.x = p.y;
  checks.fail_if("pts-0-x", (pts[0].x != 2 || pts[2].x != 6) ? true : false);

  // By value: each p is a copy.
  for (Point p : pts) p.y = 0;
  checks.fail_if("pts-1-y", (pts[1].y != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
