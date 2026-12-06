// CHECKS: target address
#include "../coverage-checks.h"
// #367, spec-only ([dcl.init.ref], [expr.const.init], [basic.start]).
// EXIT: 0
static int target = 53;
static constexpr int& bound = target;
static constexpr int* address = &bound;
static_assert(address == &target);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    bound = 59;
    checks.check("target", bool(target == 59));
    checks.check("address", bool(*address == 59));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
