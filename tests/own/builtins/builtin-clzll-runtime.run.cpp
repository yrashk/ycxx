// CHECKS: count value
#include "../coverage-checks.h"
volatile unsigned long long clzll_input = (1ULL << 32) - 1;

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    unsigned long long value = clzll_input;
    int count = __builtin_clzll(value++);
    checks.check("count", bool(count == 32));
    checks.check("value", bool(value == (1ULL << 32)));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
