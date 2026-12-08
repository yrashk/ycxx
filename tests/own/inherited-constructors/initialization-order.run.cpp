// CHECKS: object-base object-member trace
#include "../coverage-checks.h"
// [class.inhctor.init] The inherited constructor's argument is evaluated before the derived
// object's initialization. The base is initialized before the derived member.
int trace;

int record(int digit) {
    trace = trace * 10 + digit;
    return digit;
}

struct Base {
    int base;
    explicit Base(int digit) : base(record(digit)) {}
};

struct Derived : Base {
    using Base::Base;
    int member = record(3);
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    Derived object(record(1) + 1);
    checks.check("object-base", bool(object.base == 2));
    checks.check("object-member", bool(object.member == 3));
    checks.check("trace", bool(trace == 123));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
