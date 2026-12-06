// CHECKS: constant-p-0 constant-p-0-2 value
#include "../coverage-checks.h"
// #1065 GNU __builtin_constant_p inspects an operand without evaluating it.
// EXIT: 0
extern int unavailable;

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int value = 3;
  checks.fail_if("constant-p-0", (__builtin_constant_p(unavailable) != 0) ? true : false);
  checks.fail_if("constant-p-0-2", (__builtin_constant_p(++value) != 0) ? true : false);
  const int final_status = value == 3 ? 0 : 3;
  checks.check("value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
