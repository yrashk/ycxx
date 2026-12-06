// CHECKS: x-value-9 x-value-9-2 z-value g-value
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a lambda with no return statement, or only `return;`, has return type
// void ([expr.prim.lambda.closure], [dcl.spec.auto.general], [stmt.return]).
int g;

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  auto set = [](int& r, int v) { r = v; };
  int x = 0;
  set(x, 9);
  checks.fail_if("x-value-9", (x != 9) ? true : false);
  auto early = [](int& r) {
    if (r > 5) return;
    r = 100;
  };
  early(x);
  checks.fail_if("x-value-9-2", (x != 9) ? true : false);
  int z = 1;
  early(z);
  checks.fail_if("z-value", (z != 100) ? true : false);
  auto nothing = [] {};
  nothing();
  auto touch = [] { g = 5; return; };
  touch();
  const int final_status = g == 5 ? 0 : 4;
  checks.check("g-value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
