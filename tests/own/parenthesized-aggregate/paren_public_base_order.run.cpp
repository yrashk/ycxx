// CHECKS: d-value source-value d-member selector-calls
#include "../coverage-checks.h"
struct B {
    int value;
};

struct D : public B {
    int member;
};

B source;
int selector_calls = 0;
int phase = 0;

B* choose_base() {
    ++selector_calls;
    phase = phase * 10 + 1;
    return &source;
}

int change_source() {
    phase = phase * 10 + 2;
    source.value = 43;
    return 31;
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    source.value = 17;
    D d(*choose_base(), change_source());

    checks.fail_if("d-value", (d.value != 17) ? true : false);
    checks.fail_if("source-value", (source.value != 43) ? true : false);
    checks.fail_if("d-member", (d.member != 31) ? true : false);
    checks.fail_if("selector-calls", (selector_calls != 1 || phase != 12) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
