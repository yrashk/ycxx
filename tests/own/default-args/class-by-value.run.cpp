// CHECKS: area-6 area-6-2 constructed area-20 scaled-3 scaled-6 unit-w grow default-heights
#include "../coverage-checks.h"
// ι (#300): a by-value parameter of class type with a default argument: each call that uses
// the default constructs a new object, and the default can call a constructor with its own
// arguments or name a global object ([dcl.fct.default]/1, /9, [expr.call]/5).
// The global's dynamic initializer itself uses a default argument ([basic.start.dynamic], #94).
// EXIT: 0
int constructed = 0;
int default_heights = 0;

int unit_height() { return ++default_heights; }

struct Rect {
  int w, h;
  Rect(int w, int h = unit_height()) : w(w), h(h) { ++constructed; }
  Rect(const Rect& o) : w(o.w), h(o.h) { ++constructed; }
  int area() const { return w * h; }
};

Rect unit(1);

int area(Rect r = Rect(2, 3)) { return r.area(); }
int scaled(int k, Rect r = unit) { return k * r.area(); }
int grow(Rect r = Rect(1, 1)) {
  r.w += 10;  // changes this call's parameter only
  return r.w;
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  constructed = 0;
  checks.fail_if("area-6", (area() != 6) ? true : false);
  checks.fail_if("area-6-2", (area() != 6) ? true : false);
  checks.fail_if("constructed", (constructed != 2) ? true : false);   // one object per call (initialized directly from the prvalue)
  checks.fail_if("area-20", (area(Rect(4, 5)) != 20) ? true : false);
  checks.fail_if("scaled-3", (scaled(3) != 3) ? true : false);
  unit.w = 2;
  checks.fail_if("scaled-6", (scaled(3) != 6) ? true : false);     // the global is copied at each call
  checks.fail_if("unit-w", (unit.w != 2) ? true : false);
  checks.fail_if("grow", (grow() != 11 || grow() != 11) ? true : false);
  checks.fail_if("default-heights", (default_heights != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
