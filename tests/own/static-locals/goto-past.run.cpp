// CHECKS: f-result-0 f-result-0-2 inits-0 f-result-6 inits-1 f-result-0-3 f-result-7 inits-1-2
// CHECKS: backward-103 inits-2 backward-105 inits-2-2
#include "../coverage-checks.h"
// ι (#291): jumping past the declaration of a static block variable with a dynamic initializer
// is well-formed ([stmt.dcl]/2 restricts only automatic variables); the skipped variable is not
// initialized then, and is initialized the first time control does pass through its
// declaration ([stmt.dcl]/3).
// EXIT: 0
int inits = 0;

int make(int v) {
  ++inits;
  return v;
}

int f(bool skip) {
  int r = 0;
  if (skip) goto done;
  {
    static int s = make(5);
    r = ++s;
  }
done:
  return r;
}

int backward(int rounds) {
  int i = 0;
again:
  static int t = make(100);
  ++t;
  if (++i < rounds) goto again;
  return t;
}

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result-0", (f(true) != 0) ? true : false);
  checks.fail_if("f-result-0-2", (f(true) != 0) ? true : false);
  checks.fail_if("inits-0", (inits != 0) ? true : false);
  checks.fail_if("f-result-6", (f(false) != 6) ? true : false);
  checks.fail_if("inits-1", (inits != 1) ? true : false);
  checks.fail_if("f-result-0-3", (f(true) != 0) ? true : false);
  checks.fail_if("f-result-7", (f(false) != 7) ? true : false);
  checks.fail_if("inits-1-2", (inits != 1) ? true : false);
  // Re-passing the declaration through a backward goto does not initialize it again.
  checks.fail_if("backward-103", (backward(3) != 103) ? true : false);
  checks.fail_if("inits-2", (inits != 2) ? true : false);
  checks.fail_if("backward-105", (backward(2) != 105) ? true : false);
  checks.fail_if("inits-2-2", (inits != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
