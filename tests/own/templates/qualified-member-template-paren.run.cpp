// CHECKS: f-result g-result h-result
#include "../coverage-checks.h"
// A parenthesized member template-id of a dependent class is an expression, not a cast's type-id,
// outside template arguments ([temp.res.general]/4, [dcl.ambig.res], #1815).
struct A {
  template <class U> static constexpr bool b = true;
  template <class U> static constexpr int w = 5;
};
template <class T> bool f(bool x) { return (T::template b<int>) && x; }
template <class T> int g() { return (T::template w<int>) * 2; }
template <class T> int h(int x) { return (T::template w<int>) * x; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) { checks.check("f-result", bool(f<A>(true)));
  checks.check("g-result", bool(g<A>() == 10));
  checks.check("h-result", bool(h<A>(3) == 15));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
