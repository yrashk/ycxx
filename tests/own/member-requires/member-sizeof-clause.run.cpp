// CHECKS: s-1 s-2
#include "../coverage-checks.h"
// #1417 review [expr.prim.id.general]/3, [expr.sizeof]: an unevaluated operand of a member's
// requires-clause can name a non-static data member without an object.
// The clause has `this`, so the member is named through `(*this)` (#2181).
template<class T> struct S {
  T member;
  int e() requires (sizeof(member) == 4) { return 1; }
  int e() requires (sizeof(member) != 4) { return 2; }
};
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("s-1", bool(S<int>{}.e() == 1));
  checks.check("s-2", bool(S<char>{}.e() == 2));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
