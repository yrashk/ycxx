// CHECKS: bound target
#include "../coverage-checks.h"
// #367, spec-only ([dcl.init.ref], [expr.const.init], [basic.start]).
// EXIT: 0
static int target = 37;
static constinit int& bound = target;

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    checks.fail_if("bound", (&bound != &target || bound != 37) ? true : false);
    bound = 43;
    const int final_status = target == 43 ? 0 : 2;
    checks.check("target", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
