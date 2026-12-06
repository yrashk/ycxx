// CHECKS: r-value-30 made-1 r-value-311 made-2 use made-3
#include "../coverage-checks.h"
// ι (#300): a `const T&` parameter defaulted to a temporary. The temporary is created for each
// call that uses the default, is alive during the call, and is destroyed at the end of the
// full-expression containing the call, not when the call returns ([dcl.fct.default]/1,
// [class.temporary]/7 (a reference parameter), [expr.call]/5).
// EXIT: 0
int made = 0;
int destroyed = 0;

struct S {
  int v;
  S(int v) : v(v) { ++made; }
  ~S() { ++destroyed; }
};

int use(const S& s = S(3)) { return s.v * 10 + destroyed; }
int after(int r) { return r * 10 + destroyed; }  // still in the full-expression of use()

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int r = use();
  checks.fail_if("r-value-30", (r != 30) ? true : false);          // alive during the call
  checks.fail_if("made-1", (made != 1 || destroyed != 1) ? true : false);
  r = after(use());
  checks.fail_if("r-value-311", (r != 311) ? true : false);         // use() sees 1 earlier destruction, after() still sees 1
  checks.fail_if("made-2", (made != 2 || destroyed != 2) ? true : false);
  S mine(8);
  checks.fail_if("use", (use(mine) != 82) ? true : false);  // a supplied argument: no temporary
  checks.fail_if("made-3", (made != 3 || destroyed != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
