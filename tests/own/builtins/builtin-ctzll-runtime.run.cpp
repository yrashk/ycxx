// CHECKS: count ctzll
#include "../coverage-checks.h"
// REQUIRES: run
// High bits survive the conversion and the operand is evaluated once.
volatile unsigned long long ctzll_input = 1ULL << 40;

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    unsigned long long value = ctzll_input;
    int count = __builtin_ctzll(value++);
    checks.fail_if("count", (count != 40 || value != (1ULL << 40) + 1) ? true : false);
    const int final_status = __builtin_ctzll(value << 63) == 63 ? 0 : 2;
    checks.check("ctzll", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
