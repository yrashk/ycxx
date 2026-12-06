// CHECKS: point-x trace
#include "../coverage-checks.h"
struct P {
    int x;
    int y;
};

int append_digit(int* trace, int digit) {
    *trace = *trace * 10 + digit;
    return *trace;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    int trace = 0;
    P point(append_digit(&trace, 1), append_digit(&trace, 2));

    checks.fail_if("point-x", (point.x != 1 || point.y != 12) ? true : false);
    const int final_status = trace == 12 ? 0 : 2;
    checks.check("trace", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
