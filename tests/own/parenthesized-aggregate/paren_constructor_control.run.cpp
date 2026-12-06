// CHECKS: point-x point-y
#include "../coverage-checks.h"
struct P {
    int x;
    int y;

    explicit P(int first, int second) : x(first + 10), y(second + 20) {}
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    P point(2, 3);
    checks.check("point-x", bool(point.x == 12));
    checks.check("point-y", bool(point.y == 23));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
