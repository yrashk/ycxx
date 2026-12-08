// CHECKS: a-has-value-7 a-has-value-5
#include "../coverage-checks.h"
// #2564: swapping a std::expected holding a value with one holding an error
// (expected::__swap_value_with_error, [expected.object.swap]).
// EXIT: 0
#include <expected>

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  std::expected<int, long> a = 5;
  std::expected<int, long> b = std::unexpected(7L);
  a.swap(b);
  if (checks.fail_if("a-has-value-7", (a.has_value() || a.error() != 7 || !b.has_value() || *b != 5) ? true : false))
    return 1;
  swap(a, b);
  const int final_status = a.has_value() && *a == 5 && b.error() == 7 ? 0 : 2;
  checks.check("a-has-value-5", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
