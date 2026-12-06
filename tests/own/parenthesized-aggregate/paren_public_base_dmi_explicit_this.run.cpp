// CHECKS: named-base-value temporary-base-value supplied-base-value
#include "../coverage-checks.h"
struct B {
    int base_value;
};

struct D : public B {
    int member = this->base_value + 7;
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    B source{17};
    D named(source);
    D temporary(B{31});
    D supplied(B{43}, 61);

    checks.fail_if("named-base-value", (named.base_value != 17 || named.member != 24) ? true : false);
    checks.fail_if("temporary-base-value", (temporary.base_value != 31 || temporary.member != 38) ? true : false);
    checks.fail_if("supplied-base-value", (supplied.base_value != 43 || supplied.member != 61) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
