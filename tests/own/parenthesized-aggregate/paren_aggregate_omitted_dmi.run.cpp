// CHECKS: omitted-member-default supplied-member-override
#include "../coverage-checks.h"
struct P {
    int x;
    int y = x + 7;
};

using Coverage = ycxx_test::Checks<2>;

int exercise(Coverage& checks) {
    P omitted(4);
    P supplied(9, 3);

    checks.check("omitted-member-default", !(omitted.x != 4 || omitted.y != 11));
    checks.check("supplied-member-override", !(supplied.x != 9 || supplied.y != 3));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
