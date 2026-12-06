// CHECKS: log-0 log-7 log-10
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a user-provided destructor of a local class runs when its
// automatic object goes out of scope at the end of the block ([class.local], [class.dtor],
// [stmt.dcl]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int log = 0;
  {
    struct Guard {
      int& out;
      ~Guard() { out = out * 10 + 7; }
    };
    Guard g{log};
    checks.fail_if("log-0", (log != 0) ? true : false);
  }
  checks.fail_if("log-7", (log != 7) ? true : false);
  for (int i = 0; i < 3; ++i) {
    struct Inc {
      int& out;
      ~Inc() { ++out; }
    } inc{log};
  }
  checks.fail_if("log-10", (log != 10) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
