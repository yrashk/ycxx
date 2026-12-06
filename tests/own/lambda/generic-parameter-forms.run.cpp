// CHECKS: abbreviated-parameters written-template-parameters
#include "../coverage-checks.h"
// [expr.prim.lambda.general]/6: both a placeholder parameter and a written template head form a generic lambda.
using Coverage = ycxx_test::Checks<2>;

int exercise(Coverage& checks) {
    auto abbreviated = [](int value, auto) { return value; };
    auto written = []<class T>(T value) { return static_cast<int>(value); };
    checks.check("abbreviated-parameters", !(abbreviated(17, false) != 17 || abbreviated(19, 3L) != 19));
    checks.check("written-template-parameters", !(written(23L) != 23 || written(29) != 29));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
