// CHECKS: read-value-17 read-value-29
#include "../../coverage-checks.h"
// #1097 [class.virtual]: immediate members coexist with ordinary virtual dispatch.
// EXIT: 0

struct Base {
  virtual consteval int compile_time_value() const { return 2; }
  virtual int value() const { return 17; }
};

struct Derived : Base {
  consteval int compile_time_value() const override { return 3; }
  int value() const override { return 29; }
};

int read_value(const Base& object) { return object.value(); }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Base b;
  Derived d;
  checks.check("read-value-17", bool(read_value(b) == 17));
  checks.check("read-value-29", bool(read_value(d) == 29));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
