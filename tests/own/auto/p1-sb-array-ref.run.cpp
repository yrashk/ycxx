// CHECKS: arr-0 arr-1 x-value x-value-5
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `auto& [x, y] = arr;` binds the names to the array's own elements, so
// assignment through them modifies the array ([dcl.struct.bind]).
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int arr[2] = {1, 2};
  auto& [x, y] = arr;
  x = 10;
  y += 20;
  checks.fail_if("arr-0", (arr[0] != 10) ? true : false);
  checks.fail_if("arr-1", (arr[1] != 22) ? true : false);
  checks.fail_if("x-value", (&x != &arr[0] || &y != &arr[1]) ? true : false);
  arr[0] = 5;
  checks.fail_if("x-value-5", (x != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
