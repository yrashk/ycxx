// CHECKS: f-result x-value h-result s-result both
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: init-captures declare a variable of the closure initialized from an
// expression: by copy `[y = x + 1]`, by reference `[&r = x]`, from a class object, and shadowing the
// enclosing name ([expr.prim.lambda.capture], [basic.scope.lambda]).
struct Pair { int a; int b; };

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  int x = 4;
  auto f = [y = x + 1] { return y; };
  x = 40;
  checks.fail_if("f-result", (f() != 5) ? true : false);
  auto g = [&r = x] { r += 1; };
  g();
  checks.fail_if("x-value", (x != 41) ? true : false);
  Pair obj{1, 2};
  auto h = [v = obj] { return v.a + v.b; };
  obj.a = 100;
  checks.fail_if("h-result", (h() != 3) ? true : false);
  auto s = [x = x * 2] { return x; };
  checks.fail_if("s-result", (s() != 82 || x != 41) ? true : false);
  auto both = [x, n = 3] { return x + n; };
  checks.fail_if("both", (both() != 44) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
