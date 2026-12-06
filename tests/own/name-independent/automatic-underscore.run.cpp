// CHECKS: inner-binding earlier-binding initializer-order
#include "../coverage-checks.h"
// [basic.scope.scope] Each automatic declaration runs its initializer.
int trace;

int record(int digit) {
    trace = trace * 10 + digit;
    return digit;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    int _ = record(2);
    int first = _;
    auto _ = record(3);
    {
        int _ = record(4);
        checks.check("inner-binding", _ == 4);
    }
    checks.check("earlier-binding", first == 2);
    checks.check("initializer-order", trace == 234);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
