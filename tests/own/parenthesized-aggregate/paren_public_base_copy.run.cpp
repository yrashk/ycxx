// CHECKS: d-value d-member
#include "../coverage-checks.h"
struct B {
    int value;
};

struct D : public B {
    int member;
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    const B source{17};
    D d(source, 29);

    checks.fail_if("d-value", (d.value != 17) ? true : false);
    checks.fail_if("d-member", (d.member != 29) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
