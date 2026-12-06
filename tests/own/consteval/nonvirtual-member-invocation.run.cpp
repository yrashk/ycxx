// CHECKS: gauge-adjusted adjusted-in-context
#include "../coverage-checks.h"
// [expr.const.imm], [expr.call]
struct Gauge {
    int bias;

    consteval int adjusted(int delta) const {
        return this->bias + delta;
    }
};

consteval int adjusted_in_context(int bias, int delta) {
    Gauge gauge{bias};
    return gauge.adjusted(delta);
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    constexpr Gauge gauge{40};
    checks.fail_if("gauge-adjusted", (gauge.adjusted(2) != 42) ? true : false);
    checks.fail_if("adjusted-in-context", (adjusted_in_context(30, 5) != 35) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
