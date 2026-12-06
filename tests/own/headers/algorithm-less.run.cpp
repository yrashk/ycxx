// CHECKS: std-max-4 std-max-element std-max-9
#include "../coverage-checks.h"
// #1893 [comparisons.less], [alg.min.max], [temp.deduct.general]/7
// The algorithms compare through std::less<void>, whose operator() has the trailing return
// `decltype(static_cast<T&&>(t) < static_cast<U&&>(u))`.
#include <algorithm>
#include <initializer_list>

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("std-max-4", (std::max(3, 4) != 4 || std::min(3, 4) != 3) ? true : false);
  int a[] = {3, 9, 4};
  checks.fail_if("std-max-element", (*std::max_element(a, a + 3) != 9 || *std::min_element(a, a + 3) != 3) ? true : false);
  std::initializer_list<int> l{3, 9, 4};
  checks.fail_if("std-max-9", (std::max(l) != 9 || std::min(l) != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
