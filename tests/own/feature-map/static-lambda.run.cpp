// CHECKS: twice function
#include "../coverage-checks.h"
// [expr.prim.lambda.closure]: a lambda with a static call operator also converts to a function pointer.
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    auto twice = [](int value) static { return 2 * value; };
    int (*function)(int) = twice;
    checks.check("twice", bool(twice(21) == 42));
    checks.check("function", bool(function(21) == 42));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
