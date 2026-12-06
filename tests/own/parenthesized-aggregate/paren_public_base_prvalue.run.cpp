// CHECKS: result-base-value result-member
#include "../coverage-checks.h"
struct B {
    int base_value;
};

struct D : public B {
    int member;
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    D result(B{17}, 29);
    checks.check("result-base-value", bool(result.base_value == 17));
    checks.check("result-member", bool(result.member == 29));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
