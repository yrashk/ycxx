// CHECKS: a-value-13 a-value-20 a-value-2 a-result-negative-2 a-result-112 a-value-3 l-value u
// CHECKS: a-value-b c-value t
#include "../coverage-checks.h"
// α1 (#39): integer arithmetic, precedence and the usual arithmetic conversions ([expr.arith.conv]).
// EXIT: 0
using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  int a = 7, b = 3;
  long l = 1000000000L * 4;
  unsigned u = 0u - 1u;            // wraps ([basic.fundamental]/2)
  checks.fail_if("a-value-13", (a + b * 2 != 13) ? true : false);
  checks.fail_if("a-value-20", ((a + b) * 2 != 20) ? true : false);
  checks.fail_if("a-value-2", (a / b != 2 || a % b != 1) ? true : false);
  checks.fail_if("a-result-negative-2", (-a / b != -2 || -a % b != -1) ? true : false);   // truncation toward zero ([expr.mul]/4)
  checks.fail_if("a-result-112", ((a << 4) != 112 || (a >> 1) != 3) ? true : false);
  checks.fail_if("a-value-3", ((a & b) != 3 || (a | b) != 7 || (a ^ b) != 4 || ~a != -8) ? true : false);
  checks.fail_if("l-value", (l != 4000000000L) ? true : false);
  checks.fail_if("u", (u != 4294967295u) ? true : false);
  checks.fail_if("a-value-b", (!(a > b) || a < b || a <= b || !(a >= b) || a == b) ? true : false);
  char c = 'A';
  checks.fail_if("c-value", (c + 1 != 66) ? true : false);      // integral promotion ([conv.prom])
  bool t = a > b;
  checks.fail_if("t", (t + t != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
