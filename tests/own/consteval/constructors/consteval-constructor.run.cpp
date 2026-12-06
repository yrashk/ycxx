// CHECKS: sum-7 sum-3 sum-11 sum-30 doubled ordering
#include "../../coverage-checks.h"
// #102, [expr.const]: immediate invocations of consteval constructors are replaced by their
// values, so the objects they initialize hold those values at run time, and the constructors
// themselves have no code: `never_defined` is never referenced by the program.
void never_defined();
struct Point {
  consteval Point(int a, int b) : x(a), y(b) {
    if (a < 0) never_defined();
  }
  int x;
  int y;
};
int sum(Point p) { return p.x + p.y; }
Point global(10, 20);

struct Doubled {
  consteval Doubled(int);
  int value;
};
consteval Doubled::Doubled(int v) : value(v * 2) {
  if (v < 0) never_defined();
}

// libycxx's comparison-category argument (deps/libycxx/include/ycxx/core/compare.hpp).
struct literal_zero {
  consteval literal_zero(int v) noexcept {
    if (v != 0) never_defined();
  }
};
struct ordering {
  int value;
};
bool operator==(ordering o, literal_zero) { return o.value == 0; }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Point local(3, 4);
  checks.fail_if("sum-7", (sum(local) != 7) ? true : false);
  checks.fail_if("sum-3", (sum({1, 2}) != 3) ? true : false);
  checks.fail_if("sum-11", (sum(Point(5, 6)) != 11) ? true : false);
  checks.fail_if("sum-30", (sum(global) != 30) ? true : false);
  checks.fail_if("doubled", (Doubled(21).value != 42) ? true : false);
  checks.fail_if("ordering", (!(ordering{0} == 0) || ordering{1} == 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
