// CHECKS: q-a c-value
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `auto&& [a, b]` binds to an lvalue by lvalue reference and extends a prvalue's
// lifetime; the names refer to the members ([dcl.struct.bind], [class.temporary]).
struct Q {
  int a;
  int b;
};
Q make() { return Q{5, 6}; }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Q q{1, 2};
  auto&& [a, b] = q;
  a = 10;
  checks.fail_if("q-a", (q.a != 10) ? true : false);
  auto&& [c, d] = make();
  c += d;
  checks.fail_if("c-value", (c != 11) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
