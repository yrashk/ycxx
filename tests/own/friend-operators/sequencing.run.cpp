// CHECKS: order-21 order-31 order-24 order-321
#include "../coverage-checks.h"
// #1178, [over.match.oper]/2, [expr.assign]/1: an overloaded compound assignment in operator
// notation sequences its right operand before its left one.
// EXIT: 0
// XFAIL: ycxx evaluates the left operand of an overloaded compound assignment first (#1275)
struct S {
    int v = 0;
    friend S& operator+=(S& s, int i) { s.v = s.v * 100 + i; return s; }
    friend S& operator<<=(S& s, const S&) { return s; }
};
int order = 0;
S global;
S& left() { order = order * 10 + 1; return global; }
int right() { order = order * 10 + 2; return 7; }
S right_class() { order = order * 10 + 3; return S{}; }
S* left_ptr() { order = order * 10 + 4; return &global; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    left() += right();
    checks.fail_if("order-21", (order != 21 || global.v != 7) ? true : false);
    order = 0;
    left() <<= right_class();
    checks.fail_if("order-31", (order != 31) ? true : false);
    order = 0;
    *left_ptr() += right();
    checks.fail_if("order-24", (order != 24) ? true : false);
    order = 0;
    (left() += right()) <<= right_class();
    const int final_status = order == 321 ? 0 : 4;
    checks.check("order-321", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
