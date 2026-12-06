// CHECKS: full-x short-init-x
#include "../coverage-checks.h"
struct P {
    int x;
    int y;
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    P full(6, 8);
    P short_init(9);

    checks.fail_if("full-x", (full.x != 6 || full.y != 8) ? true : false);
    checks.fail_if("short-init-x", (short_init.x != 9 || short_init.y != 0) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
