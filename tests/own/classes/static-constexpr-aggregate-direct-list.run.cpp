// CHECKS: position-x position-y
#include "../coverage-checks.h"
// EXIT: 0
// [dcl.init.list], [dcl.init.aggr], [dcl.constexpr], [class.static.data]

struct Point {
  int x;
  int y;
};

class Holder {
public:
  static constexpr Point position{7, -11};
};

const Point* volatile escaped_position;

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  escaped_position = &Holder::position;
  const Point* position = escaped_position;
  checks.fail_if("position-x", (position->x != 7) ? true : false);
  checks.fail_if("position-y", (position->y != -11) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
