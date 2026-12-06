// CHECKS: named-base-value temporary-base-value
#include "../coverage-checks.h"
struct B {
    int base_value;
};

struct D : public B {
    int member;
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    B source{17};
    D named(source);
    D temporary(B{23});

    checks.fail_if("named-base-value", (named.base_value != 17 || named.member != 0) ? true : false);
    checks.fail_if("temporary-base-value", (temporary.base_value != 23 || temporary.member != 0) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
