// CHECKS: sizeof-t-1 sizeof-t-3 sizeof-t-sizeof sizeof-t-3-2 r1 r2 r3
#include "../coverage-checks.h"
// Local classes (#117), spec-only: two sibling blocks of one function define different local classes
// with the same name; each block sees its own, and an inner block's class hides an outer one
// ([class.local], [basic.scope.block], [basic.scope.hiding]).
using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  int r1 = 0, r2 = 0, r3 = 0;
  {
    struct T {
      char c;
      int f() const { return 1; }
    };
    T t{'x'};
    checks.fail_if("sizeof-t-1", (sizeof(T) != 1) ? true : false);
    r1 = t.f() + t.c;
  }
  {
    struct T {
      int a, b, c;
      int f() const { return a + b + c; }
    };
    T t{1, 2, 3};
    checks.fail_if("sizeof-t-3", (sizeof(T) != 3 * sizeof(int)) ? true : false);
    r2 = t.f();
    {
      struct T { long long v; };
      T inner{40};
      checks.fail_if("sizeof-t-sizeof", (sizeof(T) != sizeof(long long)) ? true : false);
      r3 = static_cast<int>(inner.v);
    }
    checks.fail_if("sizeof-t-3-2", (sizeof(T) != 3 * sizeof(int)) ? true : false);
  }
  checks.fail_if("r1", (r1 != 1 + 'x') ? true : false);
  checks.fail_if("r2", (r2 != 6) ? true : false);
  checks.fail_if("r3", (r3 != 40) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
