// CHECKS: state-initialization-calls-1 state-bound state-bound-41 state-bound-53 state-second
// CHECKS: state-initialization-calls-1-2
#include "../coverage-checks.h"
// #367, spec-only ([dcl.init.ref], [expr.const.init], [basic.start]).
// EXIT: 0
namespace state {
static int first = 31;
static int second = 41;
static volatile int select_second = 1;
static int initialization_calls = 0;

int& choose_target() {
    ++initialization_calls;
    if (select_second != 0) return second;
    return first;
}

static int& bound = choose_target();
static int* observed_address = &bound;
static int observed_value = bound;
static int observed_call_count = initialization_calls;
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
    checks.fail_if("state-initialization-calls-1", (state::initialization_calls != 1 || state::observed_call_count != 1) ? true : false);
    checks.fail_if("state-bound", (&state::bound != &state::second || state::observed_address != &state::second) ? true : false);
    checks.fail_if("state-bound-41", (state::bound != 41 || state::observed_value != 41) ? true : false);

    state::select_second = 0;
    state::second = 53;
    checks.fail_if("state-bound-53", (&state::bound != &state::second || state::bound != 53) ? true : false);

    state::bound = 61;
    checks.fail_if("state-second", (state::second != 61 || state::first != 31) ? true : false);
    checks.fail_if("state-initialization-calls-1-2", (state::initialization_calls != 1 || state::observed_value != 41) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
