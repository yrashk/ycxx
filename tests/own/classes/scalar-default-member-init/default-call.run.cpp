// CHECKS: calls first-limit
#include "../../coverage-checks.h"
int calls;
int next_value() { return 12 + ++calls; }

struct Settings { int limit = next_value(); };

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Settings first;
  Settings second;
  checks.fail_if("calls", (calls != 2) ? true : false);
  checks.fail_if("first-limit", (first.limit != 13 || second.limit != 14) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
