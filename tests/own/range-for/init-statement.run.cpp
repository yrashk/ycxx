// CHECKS: s-value-6 s-value-24 bags-made n-value s-value-7 order x0
#include "../coverage-checks.h"
// ι (#298): C++20's init-statement in a range-based for: a simple-declaration of an array used
// as the range, an object of class type made by a function and iterated by reference, an
// expression-statement; names declared by the init-statement are in scope in the range
// expression and the body, and only there
// ([stmt.ranged]/1, [stmt.pre], [basic.scope.block]).
// EXIT: 0
struct Bag {
  int v[3];
  int* begin() { return v; }
  int* end() { return v + 3; }
};

int bags_made = 0;
Bag make() {
  ++bags_made;
  Bag b;
  b.v[0] = 4;
  b.v[1] = 5;
  b.v[2] = 6;
  return b;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  int s = 0;
  for (int a[3] = {1, 2, 3}; int x : a) s += x;
  checks.fail_if("s-value-6", (s != 6) ? true : false);

  // The init-statement's object is modified through the loop variable and observed in the body.
  s = 0;
  for (Bag t = make(); auto& x : t) {
    x *= 2;
    s += t.v[0];
  }
  checks.fail_if("s-value-24", (s != 24) ? true : false);
  checks.fail_if("bags-made", (bags_made != 1) ? true : false);

  // An expression-statement.
  int n = 0;
  int a[4] = {1, 1, 1, 1};
  for (n = 10; int x : a) n += x;
  checks.fail_if("n-value", (n != 14) ? true : false);

  // A name from the init-statement used in the range expression.
  int grid[2][2] = {{1, 2}, {3, 4}};
  s = 0;
  for (int row = 1; int x : grid[row]) s += x;
  checks.fail_if("s-value-7", (s != 7) ? true : false);

  // The init-statement runs once, before the range expression.
  int order = 0;
  for (order = 1; int x : a) {
    checks.fail_if("order", (order != 1) ? true : false);
    s += x;
  }

  // An init name shadows an outer one only for the loop.
  int x0 = 100;
  for (int x0 = 0; int x : a) x0 += x;
  checks.fail_if("x0", (x0 != 100) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
