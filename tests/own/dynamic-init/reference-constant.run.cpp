// CHECKS: state-bound state-bound-19 state-target state-bound-29
#include "../coverage-checks.h"
// #367, spec-only ([dcl.init.ref], [expr.const.init], [basic.start]).
// EXIT: 0
namespace state {
static int target = 19;
static int& bound = target;
static int* volatile observed_address = &bound;
static int observed_value = bound;
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    checks.fail_if("state-bound", (&state::bound != &state::target || state::observed_address != &state::target) ? true : false);
    checks.fail_if("state-bound-19", (state::bound != 19 || state::observed_value != 19) ? true : false);

    state::bound = 23;
    checks.fail_if("state-target", (state::target != 23) ? true : false);

    state::target = 29;
    checks.fail_if("state-bound-29", (state::bound != 29 || &state::bound != state::observed_address) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
