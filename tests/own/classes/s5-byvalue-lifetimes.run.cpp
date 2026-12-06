// CHECKS: r-value-1 r-value-2 b-v destroyed c-v constructed
#include "../coverage-checks.h"
// #116: a parameter of class type is an object the caller initializes from the argument and
// destroys at the end of the full-expression ([expr.call]/7; Itanium C++ ABI §3.1.2.3); a class
// result initializes the caller's object directly ([stmt.return], [class.copy.elision]/1:
// returning a prvalue copies nothing); a discarded result is a temporary ([expr.context]/2).
// EXIT: 0
int constructed = 0, copied = 0, destroyed = 0;
struct T {
  int v;
  T(int x) : v(x) { ++constructed; }
  T(const T& o) : v(o.v) { ++copied; }
  ~T() { ++destroyed; }
};
int take(T t) { return t.v; }
T make(int v) { return T(v); }
T pass(T t) { return T(t.v + 1); }
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  T a(1);
  int r = take(a);  // copied in, destroyed at the end of this full-expression
  checks.fail_if("r-value-1", (r != 1 || copied != 1 || destroyed != 1) ? true : false);
  r = take(T(2));   // a prvalue argument initializes the parameter: no copy
  checks.fail_if("r-value-2", (r != 2 || copied != 1 || destroyed != 2) ? true : false);
  T b = make(3);
  checks.fail_if("b-v", (b.v != 3 || copied != 1 || destroyed != 2) ? true : false);          // no copy, no temporary
  make(4);
  checks.fail_if("destroyed", (destroyed != 3) ? true : false);                                      // the discarded result
  T c = pass(b);
  checks.fail_if("c-v", (c.v != 4 || copied != 2 || destroyed != 4) ? true : false);           // b copied in, destroyed
  const int final_status = constructed == 5 ? 0 : 6;
  checks.check("constructed", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
