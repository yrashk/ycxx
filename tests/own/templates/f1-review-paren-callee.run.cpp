// CHECKS: f-value f-result
#include "../coverage-checks.h"
// ζ f1 (#88), from the step's review: a parenthesized function template name, and a parenthesized
// template-id, are called like the name ([expr.prim.paren], [temp.names]); no argument-dependent
// lookup applies ([basic.lookup.argdep]/1).
// EXIT: 0
template<class T> int f(T) { return 1; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-value", ((f)(1) != 1) ? true : false);
  checks.fail_if("f-result", ((f<long>)(2) != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
