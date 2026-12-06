// CHECKS: r-result-1 r-result-2 r-result-2-2 r-result-1-2 r-result-2-3 r-result-2-4
#include "../coverage-checks.h"
// ζ f1 (#88): r(T&) against r(const T&): for a non-const lvalue the binding to the less
// cv-qualified reference is the better conversion; for a const lvalue both bind the same way and
// partial ordering makes r(const T&) more specialized; an rvalue binds only to r(const T&)
// ([over.ics.rank], [temp.func.order], [temp.deduct.partial]).
// EXIT: 0
template<class T>
int r(T&) { return 1; }
template<class T>
int r(const T&) { return 2; }

struct S {
  int v;
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int i = 0;
  const int ci = 0;
  S s{1};
  const S cs{2};
  checks.fail_if("r-result-1", (r(i) != 1) ? true : false);
  checks.fail_if("r-result-2", (r(ci) != 2) ? true : false);
  checks.fail_if("r-result-2-2", (r(5) != 2) ? true : false);
  checks.fail_if("r-result-1-2", (r(s) != 1) ? true : false);
  checks.fail_if("r-result-2-3", (r(cs) != 2) ? true : false);
  checks.fail_if("r-result-2-4", (r(i + 1) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
