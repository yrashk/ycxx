// CHECKS: s-describe t-describe q-describe p-sides p-base-sides r-both t-both q-parent p-weight
#include "../../coverage-checks.h"
// #309 [class.virtual], [expr.call]: a virtual call through implicit `this` dispatches to the
// final overrider; a qualified name (`Base::f()` with implicit `this`) suppresses virtual dispatch.
// EXIT: 0

struct Shape {
  virtual int sides() { return 0; }
  virtual int weight() { return 1; }
  int describe() { return sides() * 10 + weight(); }
  int base_sides() { return Shape::sides(); }
};

struct Triangle : Shape {
  int sides() override { return 3; }
  int both() { return Shape::sides() * 100 + sides(); }
};

struct Square : Triangle {
  int sides() override { return 4; }
  int weight() override { return 2 + Triangle::weight(); }
  int parent() { return Triangle::sides(); }
};

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  Shape s;
  Triangle t;
  Square q;
  checks.fail_if("s-describe", (s.describe() != 1) ? true : false);
  checks.fail_if("t-describe", (t.describe() != 31) ? true : false);
  checks.fail_if("q-describe", (q.describe() != 43) ? true : false);
  Shape* p = &q;
  checks.fail_if("p-sides", (p->sides() != 4) ? true : false);
  checks.fail_if("p-base-sides", (p->base_sides() != 0) ? true : false);
  Triangle& r = q;
  checks.fail_if("r-both", (r.both() != 4) ? true : false);
  checks.fail_if("t-both", (t.both() != 3) ? true : false);
  checks.fail_if("q-parent", (q.parent() != 3) ? true : false);
  checks.fail_if("p-weight", (p->weight() != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
