// CHECKS: std-max-9 std-min-3 std-max-2 std-min-b
#include "../coverage-checks.h"
// [alg.min.max]: std::max and std::min take a std::initializer_list<T> by value, deducing T
// from the braced list ([temp.deduct.call]/1, #231).
#include <algorithm>

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("std-max-9", (std::max({3, 9, 4}) != 9) ? true : false);
  checks.fail_if("std-min-3", (std::min({3, 9, 4}) != 3) ? true : false);
  checks.fail_if("std-max-2", (std::max({2.5, 1.5}) != 2.5) ? true : false);
  checks.fail_if("std-min-b", (std::min({'q', 'b', 'x'}) != 'b') ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
