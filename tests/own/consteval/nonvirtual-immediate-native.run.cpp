// CHECKS: member specialization offset-runtime-member runtime-template
#include "../coverage-checks.h"
// [expr.const.imm], [expr.const.core], [dcl.constexpr]
int immediate_fallback(int input) { return input - 100; }
int runtime_fallback(int input) { return input + 10; }

struct Offset {
    int base;

    consteval int immediate_member(int input) const {
        if (input < 0)
            return immediate_fallback(input) + base;
        return base + input;
    }

    constexpr int runtime_member(int input) const {
        if (input < 0)
            return runtime_fallback(input) + base;
        return base + input;
    }
};

template<int Base>
consteval int immediate_template(int input) {
    if (input < 0)
        return immediate_fallback(input) + Base;
    return Base + input;
}

template<int Base>
constexpr int runtime_template(int input) {
    if (input < 0)
        return runtime_fallback(input) + Base;
    return Base + input;
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    constexpr Offset offset{9};
    int member = offset.immediate_member(5);
    int specialization = immediate_template<20>(3);
    checks.fail_if("member", (member != 14) ? true : false);
    checks.fail_if("specialization", (specialization != 23) ? true : false);

    volatile int input = -4;
    checks.fail_if("offset-runtime-member", (offset.runtime_member(input) != 15) ? true : false);
    checks.fail_if("runtime-template", (runtime_template<20>(input) != 26) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
