// CHECKS: d d-operator-true d-operator-9 i-value l-value d-self b-value
#include "../coverage-checks.h"
// Using-declarations of conversion functions: `using B::operator bool;` makes the base's
// conversion function a member of the derived class for lookup, and a derived conversion function
// to the same type hides it ([namespace.udecl]/1, /11, [class.conv.fct], [over.match.conv]).
// (#1150)
// XFAIL: ycxx an unqualified conversion-function-id is not named in an expression (#339)
struct B {
  operator bool() const { return true; }
  operator int() const { return 7; }
  operator long() const { return 8; }
};
struct D : B {
  using B::operator bool;
  using B::operator int;
  operator int() const { return 9; }   // hides B::operator int
  int self() const { return operator int() + (operator bool() ? 100 : 0); }
};
using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  D d;
  int bad = 0;
  if (checks.fail_if("d", bool(!d))) bad |= 1;
  if (checks.fail_if("d-operator-true", bool(d.operator bool() != true))) bad |= 2;
  if (checks.fail_if("d-operator-9", bool(d.operator int() != 9))) bad |= 4;
  int i = d;
  if (checks.fail_if("i-value", bool(i != 9))) bad |= 8;
  long l = d.operator long();
  if (checks.fail_if("l-value", bool(l != 8))) bad |= 16;
  if (checks.fail_if("d-self", bool(d.self() != 109))) bad |= 32;
  bool b = static_cast<bool>(d);
  if (checks.fail_if("b-value", bool(!b))) bad |= 64;
  return bad;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
