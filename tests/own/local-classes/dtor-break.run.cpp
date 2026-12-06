// CHECKS: iterations destroyed n-value
#include "../coverage-checks.h"
// Local classes (#117), spec-only: break and continue out of a loop body destroy the local-class
// objects declared in that iteration's block ([stmt.break], [stmt.cont], [stmt.jump.general],
// [class.dtor]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int destroyed = 0;
  int iterations = 0;
  for (int i = 0; i < 10; ++i) {
    struct Count {
      int& out;
      ~Count() { ++out; }
    } c{destroyed};
    ++iterations;
    if (i % 2 == 0) continue;
    if (i == 5) break;
  }
  checks.fail_if("iterations", (iterations != 6) ? true : false);
  checks.fail_if("destroyed", (destroyed != 6) ? true : false);
  int n = 0;
  while (true) {
    struct Mark {
      int& out;
      ~Mark() { out += 100; }
    } m{n};
    break;
  }
  checks.fail_if("n-value", (n != 100) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
