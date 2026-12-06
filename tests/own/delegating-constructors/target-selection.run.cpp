// CHECKS: parens-value braces-value defaults-value
#include "../coverage-checks.h"
struct C {
    int value;

    C(int value) : C(value, 0) {}
    C(char value) : C{value, 0L} {}
    C();

    C(int value, int extra);
    C(int value, long extra);
    C(long value, int extra = 40);
};

C::C() : C(7L) {}

C::C(int value, int extra) : value(value + extra + 10) {}

C::C(int value, long extra) : value(value + extra + 20) {}

C::C(long value, int extra) : value(value + extra) {}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    C parens(7);
    C braces('a');
    C defaults;
    checks.fail_if("parens-value", (parens.value != 17) ? true : false);
    checks.fail_if("braces-value", (braces.value != 'a' + 20) ? true : false);
    checks.fail_if("defaults-value", (defaults.value != 47) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
