// CHECKS: f-result-5 log-1 f-result-6 log-21
#include "../coverage-checks.h"
// Local classes (#117), spec-only: leaving a function by an early return destroys the automatic
// local-class objects already constructed, and not the ones not yet reached ([stmt.return],
// [stmt.jump.general], [class.dtor]).
int f(int& log, bool early) {
  struct Tag {
    int& out;
    int id;
    ~Tag() { out = out * 10 + id; }
  };
  Tag a{log, 1};
  if (early) return 5;
  Tag b{log, 2};
  return 6;
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int log = 0;
  checks.fail_if("f-result-5", (f(log, true) != 5) ? true : false);
  checks.fail_if("log-1", (log != 1) ? true : false);
  log = 0;
  checks.fail_if("f-result-6", (f(log, false) != 6) ? true : false);
  checks.fail_if("log-21", (log != 21) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
