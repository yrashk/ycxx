// CHECKS: g-value q-value value
#include "../coverage-checks.h"
// [stmt.ambig]/2: a grouped declarator followed by a parenthesized initializer.
struct Value {
  int value;
  Value(int a, int b) : value(a * 10 + b) {}
  Value operator()(int a, int b) const { return Value(value + a, b); }
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int h = 4;
  Value (g)(h, 2), (q)(2, h);
  checks.check("g-value", bool(g.value == 42));
  checks.check("q-value", bool(q.value == 24));
  checks.check("value", bool(Value(g)(1, 2).value == 432));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
