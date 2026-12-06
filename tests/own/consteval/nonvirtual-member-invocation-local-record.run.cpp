// CHECKS: first-aliases-second first-aliases-first first-read-value
#include "../coverage-checks.h"
// [expr.const.core], [expr.const.init], [basic.life]
struct Record {
    int value;
    mutable int cache;

    consteval bool aliases(const Record& other) const {
        const Record& self = *this;
        return &self == &other;
    }

    consteval int read_value() const {
        return value;
    }
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    constexpr Record first{42, 7};
    constexpr Record second{42, 7};

    checks.fail_if("first-aliases-second", (first.aliases(second)) ? true : false);
    checks.fail_if("first-aliases-first", (!first.aliases(first)) ? true : false);
    checks.fail_if("first-read-value", (first.read_value() != 42) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
