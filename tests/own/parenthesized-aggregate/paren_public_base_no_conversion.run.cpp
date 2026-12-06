// CHECKS: with-base-base-value with-empty-base-member
#include "../coverage-checks.h"
struct B {
    int base_value;
};

struct D : public B {
    int member;
};

struct EmptyB {};

struct EmptyD : public EmptyB {
    int member;
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    B source{19};
    D with_base(source);
    checks.fail_if("with-base-base-value", (with_base.base_value != 19 || with_base.member != 0) ? true : false);

    EmptyB empty;
    EmptyD with_empty_base(empty);
    const int final_status = with_empty_base.member == 0 ? 0 : 2;
    checks.check("with-empty-base-member", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
