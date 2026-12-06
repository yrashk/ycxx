// CHECKS: written-value inherited-value
#include "../coverage-checks.h"
// [namespace.udecl] A derived constructor hides the corresponding inherited constructor.
struct Base {
    int value;
    explicit Base(int n) : value(n) {}
    explicit Base(double) : value(30) {}
};

struct Derived : Base {
    using Base::Base;
    explicit Derived(int n) : Base(n + 9) {}
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    Derived written(1);
    Derived inherited(2.5);
    checks.check("written-value", bool(written.value == 10));
    checks.check("inherited-value", bool(inherited.value == 30));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
