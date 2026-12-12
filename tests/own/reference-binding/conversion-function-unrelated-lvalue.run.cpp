// XFAIL: clang Clang 23.1.6 rejects binding from the conversion function's unrelated lvalue result (#2694).
// CHECKS: standard-temporary
#include "../coverage-checks.h"

// [dcl.init.ref]/5.4 allows a standard conversion from the result's unrelated type.
short value = 7;
struct ShortRef { operator short&() { return value; } };

int main() {
  int&& result = ShortRef{};
  const int initial = result;
  result = 9;
  ycxx_test::Checks<1> checks;
  checks.fail_if("standard-temporary", (initial != 7 || result != 9 || value != 7) ? true : false);
  checks.report();
  return checks.passed() ? 0 : 1;
}
