// CHECKS: address-from-declaration bound target
#include "../coverage-checks.h"
// #367, spec-only ([dcl.init.ref], [expr.const.init], [basic.start]).
// EXIT: 0
namespace {
extern int& bound;

int* address_from_declaration() {
    return &bound;
}

int target = 47;
int& bound = target;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    checks.fail_if("address-from-declaration", bool(address_from_declaration() != &target || bound != 47));
    *address_from_declaration() = 49;
    checks.check("bound", bool(bound == 49));
    checks.check("target", bool(target == 49));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
