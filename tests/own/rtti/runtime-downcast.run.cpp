// CHECKS: dynamic-cast-base dynamic-cast-mismatch-nonnull
#include "../coverage-checks.h"
// [expr.dynamic.cast] The runtime checks both a successful downcast and an object
// of a different derived type.
struct Base { virtual ~Base() {} };
struct Derived : Base {};
struct Other : Base {};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    Derived object;
    Other other;
    Base* base = &object;
    Base* mismatch = &other;
    checks.check("dynamic-cast-base", bool(dynamic_cast<Derived*>(base) == &object));
    checks.check("dynamic-cast-mismatch-nonnull", bool(dynamic_cast<Derived*>(mismatch) == nullptr));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
