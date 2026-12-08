// CHECKS: base-prvalue base-before-member base-value-category
#include "../coverage-checks.h"
struct B {
    int base_value;
};

struct D : public B {
    int member;
};

using Coverage = ycxx_test::Checks<3>;

int exercise(Coverage& checks) {
    int phase = 0;
    D result(B{++phase}, phase + 20);

    if (checks.fail_if("base-prvalue", result.base_value != 1))
      return 1;
    if (checks.fail_if("base-before-member", result.member != 21))
      return 2;
    const int final_status = phase == 1 ? 0 : 3;
    checks.check("base-value-category", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
