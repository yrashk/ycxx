// CHECKS: a-x b-x point c-x d-x sum e-x arr-2-x w-tag v-tag
#include "../coverage-checks.h"
// ι (#300): a constructor whose every parameter has a default argument is a default constructor:
// it initializes `S s;`, `S s{};`, `S()` and the elements of an array; with one argument it is a
// converting constructor used in copy-initialization and for a function argument
// ([class.default.ctor]/1, [class.conv.ctor]/1, [dcl.init.general], [dcl.fct.default]/1).
// EXIT: 0
struct Point {
  int x, y;
  Point(int x = 1, int y = 2) : x(x), y(y) {}
};

struct Wrap {
  Point p;  // default-initialized by Point's default constructor
  int tag;
  Wrap(int tag = 9) : tag(tag) {}
};

int sum(Point p) { return p.x + p.y; }

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  Point a;
  checks.fail_if("a-x", (a.x != 1 || a.y != 2) ? true : false);
  Point b{};
  checks.fail_if("b-x", (b.x != 1 || b.y != 2) ? true : false);
  checks.fail_if("point", (Point().y != 2) ? true : false);
  Point c(5);
  checks.fail_if("c-x", (c.x != 5 || c.y != 2) ? true : false);
  Point d = 7;  // the converting constructor, the second argument from its default
  checks.fail_if("d-x", (d.x != 7 || d.y != 2) ? true : false);
  checks.fail_if("sum", (sum(4) != 6) ? true : false);
  Point e(3, 4);
  checks.fail_if("e-x", (e.x != 3 || e.y != 4) ? true : false);
  Point arr[3];
  checks.fail_if("arr-2-x", (arr[2].x != 1 || arr[2].y != 2) ? true : false);
  Wrap w;
  checks.fail_if("w-tag", (w.tag != 9 || w.p.x != 1 || w.p.y != 2) ? true : false);
  Wrap v(4);
  checks.fail_if("v-tag", (v.tag != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
