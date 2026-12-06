// CHECKS: call-on-local call-on-parenthesized-local
#include "../coverage-checks.h"
// [expr.const.core], [expr.call]
struct Record {
    int value;

    consteval int get() const { return 7; }
};

int call_on_local(int value) {
    Record record{value};
    return record.get();
}

int call_on_parenthesized_local(int value) {
    Record record{value};
    return (record).get();
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    checks.fail_if("call-on-local", (call_on_local(42) != 7) ? true : false);
    checks.fail_if("call-on-parenthesized-local", (call_on_parenthesized_local(19) != 7) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
