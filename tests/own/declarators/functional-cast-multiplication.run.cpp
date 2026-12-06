// CHECKS: first-value nested-value pair-value
#include "../coverage-checks.h"
// [dcl.ambig.res], [expr.mul] (#1881).
// EXIT: 0
struct Record {
  unsigned value;
  Record(unsigned number, unsigned offset = 0) : value(number + offset) {}
};

Record named_parameter(unsigned(value));
Record pointer_parameter(unsigned(*value));
static_assert(__is_same(decltype(named_parameter), Record(unsigned)));
static_assert(__is_same(decltype(pointer_parameter), Record(unsigned*)));

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int n = 3;
  Record first(unsigned(n) * 20);
  Record nested(unsigned((n)) * 20);
  Record pair(unsigned(n) * 20, 1);
  checks.fail_if("first-value", bool(first.value != 60));
  checks.fail_if("nested-value", bool(nested.value != 60));
  checks.fail_if("pair-value", bool(pair.value != 61));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
