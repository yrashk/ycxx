// CHECKS: bump-2 bump-3
#include "../coverage-checks.h"
// [expr.const], [stmt.dcl], [dcl.constinit] (#374).
// EXIT: 0
constexpr int read_usable_static() {
  static constexpr int stable = 7;
  constexpr auto pointer = &stable;
  return *pointer;
}
static_assert(read_usable_static() == 7);

int bump() {
  static int value = 1;
  constinit static int* saved = &value;
  constexpr int* direct = &(value);
  static_assert(direct == &value);
  return saved == direct ? ++*saved : -1;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("bump-2", bool(bump() != 2));
  checks.fail_if("bump-3", bool(bump() != 3));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
