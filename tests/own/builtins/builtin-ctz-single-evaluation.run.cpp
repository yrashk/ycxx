// CHECKS: calls result
#include "../coverage-checks.h"
// REQUIRES: run
// A nonzero runtime operand and one call to the argument expression.
unsigned int sample(int& calls, int argc) {
    ++calls;
    return argc == 1 ? 40u : 192u;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks, int argc, char**) {
    int calls = 0;
    int result = __builtin_ctz(sample(calls, argc));
    checks.fail_if("calls", (calls != 1) ? true : false);
    const int final_status = result == (argc == 1 ? 3 : 6) ? 0 : 2;
    checks.check("result", final_status == 0);
    return final_status;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
