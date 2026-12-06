// CHECKS: static-cast-number-7 static-cast-number-17
#include "../coverage-checks.h"
// [expr.static.cast], [over.match.conv], [class.conv.fct]
struct Number {
  int value;
  operator int() const { return value; }
  operator long() const { return value + 10; }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  const Number number{7};
  checks.fail_if("static-cast-number-7", bool(static_cast<int>(number) != 7));
  checks.fail_if("static-cast-number-17", bool(static_cast<long>(number) != 17));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
