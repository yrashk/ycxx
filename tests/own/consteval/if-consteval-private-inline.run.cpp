// CHECKS: choice-positive choice-negative
#include "../coverage-checks.h"
// [stmt.if], [dcl.constexpr]
class Choice {
    static constexpr int compile_time(int value) { return value + 20; }

public:
    static constexpr int positive(int value) {
        if consteval {
            return compile_time(value);
        } else {
            return value + 1;
        }
    }

    static constexpr int negative(int value) {
        if !consteval {
            return value - 3;
        } else {
            return compile_time(value) + 2;
        }
    }
};

static_assert(Choice::positive(4) == 24);
static_assert(Choice::negative(4) == 26);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    volatile int input = 4;
    checks.fail_if("choice-positive", (Choice::positive(input) != 5) ? true : false);
    checks.fail_if("choice-negative", (Choice::negative(input) != 1) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
