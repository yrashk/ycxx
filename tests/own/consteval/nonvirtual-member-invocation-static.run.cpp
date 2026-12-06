// CHECKS: gauge-doubled doubled-through-object
#include "../coverage-checks.h"
// [expr.const.imm], [expr.call], [expr.ref]
struct Gauge {
    int bias;

    static consteval int doubled(int value) {
        return 2 * value;
    }
};

consteval int doubled_through_object(int bias, int value) {
    Gauge gauge{0};
    int doubled = (gauge.bias = bias, gauge).doubled(value);
    return doubled + gauge.bias;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    checks.fail_if("gauge-doubled", (Gauge::doubled(21) != 42) ? true : false);
    checks.fail_if("doubled-through-object", (doubled_through_object(8, 4) != 16) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
