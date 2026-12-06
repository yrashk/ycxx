// CHECKS: r-scale target-10 s-scale target-54
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a local aggregate with a reference member bound to an
// enclosing automatic variable by aggregate initialization, and default member initializers used
// for the omitted members ([class.local], [dcl.init.aggr], [class.mem.general]).
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int target = 1;
  struct R {
    int& ref;
    int scale = 3;
    int bias = 4;
  };
  R r{target};
  checks.fail_if("r-scale", (r.scale != 3 || r.bias != 4) ? true : false);
  r.ref = 10;
  checks.fail_if("target-10", (target != 10) ? true : false);
  R s{target, 5};
  checks.fail_if("s-scale", (s.scale != 5 || s.bias != 4) ? true : false);
  s.ref = s.ref * s.scale + s.bias;
  checks.fail_if("target-54", (target != 54) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
