// CHECKS: input-get true false
#include "../coverage-checks.h"
// [expr.const.core], [expr.context]
struct Record {
    int value;

    static consteval int get() { return 7; }
};

using Coverage = ycxx_test::Checks<3>;

int check_reference_receiver(Record& input, Coverage* checks = nullptr) {
    Record local{19};
    if (Coverage::fail_if(checks, "input-get", bool(input.get() != 7)) && !checks) return 1;
    if (Coverage::fail_if(checks, "true", bool((true ? input : local).get() != 7)) && !checks) return 2;
    if (Coverage::fail_if(checks, "false", bool((false ? input : local).get() != 7)) && !checks) return 3;
    return 0;
}

int main() {
    Record input{42};
    Coverage checks;
    const int status = check_reference_receiver(input, &checks);
    checks.report();
    return status ? status : (checks.passed() ? 0 : 1);
}
