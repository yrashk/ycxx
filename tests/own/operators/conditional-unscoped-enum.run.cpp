// CHECKS: f-result h-result m-value
#include "../coverage-checks.h"
// #1833: [expr.cond]/7.2: operands of arithmetic or enumeration type take the usual arithmetic
// conversions, where an unscoped enumeration is promoted ([expr.arith.conv]/1.3, [conv.prom]).
// From libycxx `ycxx/core/cmath_fp.hpp` (`__inexact ? __fe_inexact : 0`).
enum : int { a = 1, b = 2 };
enum L : long { l = 3 };
enum P { p = 4 };
int f(bool c) { int x = c ? a : 0; return x; }
template <class T> int g(bool c) { int x = c ? a : 0; return x; }
template <class T> T h(T v, bool c) { return c ? b : v; }
static_assert(sizeof(true ? l : 0) == sizeof(long));
static_assert(sizeof(true ? 0u : l) == sizeof(long));
static_assert(sizeof(true ? p : 'c') == sizeof(int));
static_assert((false ? p : true) == 1);
constexpr int k = true ? b : 7;
static_assert(k == 2);
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result", (f(true) + g<int>(false) != 1) ? true : false);
  checks.fail_if("h-result", (h(5L, true) != 2 || h(5L, false) != 5) ? true : false);
  bool c = false;
  long m = c ? l : -1;
  const int final_status = m == -1 ? 0 : 3;
  checks.check("m-value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
