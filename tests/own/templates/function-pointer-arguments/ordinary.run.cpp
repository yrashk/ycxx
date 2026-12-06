// CHECKS: dispatch-8 dispatch-8-2 dispatch-15 dispatch-15-2
#include "../../coverage-checks.h"
int add_three(int value) {
    return value + 3;
}

int triple(int value) {
    return value * 3;
}

template<int (*Implementation)(int)>
int dispatch(int value) {
    return Implementation(value);
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    checks.fail_if("dispatch-8", (dispatch<add_three>(5) != 8) ? true : false);
    checks.fail_if("dispatch-8-2", (dispatch<&add_three>(5) != 8) ? true : false);
    checks.fail_if("dispatch-15", (dispatch<triple>(5) != 15) ? true : false);
    checks.fail_if("dispatch-15-2", (dispatch<&triple>(5) != 15) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
