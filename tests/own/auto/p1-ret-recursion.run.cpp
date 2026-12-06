// CHECKS: sum fact
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: once a return statement has been seen, the deduced return type can be used in
// the rest of the function, including in a recursive call ([dcl.spec.auto.general] example of
// `sum`, [dcl.type.auto.deduct]).
auto sum(int i) {
  if (i == 1)
    return i;
  else
    return sum(i - 1) + i;
}

auto fact(long n) {
  if (n <= 1) return 1L;
  return n * fact(n - 1);
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("sum", (sum(4) != 10) ? true : false);
  checks.fail_if("fact", (fact(5) != 120) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
