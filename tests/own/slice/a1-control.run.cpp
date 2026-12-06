// CHECKS: sum n-value m-value false calls x-value
#include "../coverage-checks.h"
// α1 (#39): if/else, while, do, for, break, continue, ?:, && and || short-circuit ([stmt], [expr.log.and]).
// EXIT: 0
int calls = 0;
bool bump() { ++calls; return true; }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int sum = 0;
  for (int i = 0; i < 10; ++i) {
    if (i == 3) continue;
    if (i == 8) break;
    sum += i;
  }
  checks.fail_if("sum", (sum != 25) ? true : false);
  int n = 0;
  while (n < 5) n++;
  do { n += 10; } while (n < 30);
  checks.fail_if("n-value", (n != 35) ? true : false);
  int m = n > 30 ? 1 : 2;
  checks.fail_if("m-value", (m != 1) ? true : false);
  checks.fail_if("false", (false && bump()) ? true : false);
  if (true || bump()) {} else return 5;
  checks.fail_if("calls", (calls != 0) ? true : false);
  int x = 5;
  x *= 3; x -= 1; x /= 2; x %= 4; x <<= 3; x >>= 1; x |= 1; x &= 7; x ^= 2;
  checks.fail_if("x-value", (x != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
