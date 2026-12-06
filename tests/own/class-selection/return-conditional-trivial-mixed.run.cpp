// CHECKS: copied-payload made-payload
#include "../coverage-checks.h"
// [stmt.return]/2, [expr.cond]/6,7.1, [class.temporary]/3
struct Value {
  int payload;
};

Value choose_value(bool copy_existing, Value& existing, int replacement) noexcept {
  return copy_existing ? existing : Value{replacement};
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Value existing{17};
  Value copied = choose_value(true, existing, 46);
  Value made = choose_value(false, existing, 46);
  checks.fail_if("copied-payload", (copied.payload != 17) ? true : false);
  checks.fail_if("made-payload", (made.payload != 46) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
