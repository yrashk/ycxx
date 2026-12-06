// CHECKS: g-result h-result p-result q-result v-result
#include "../coverage-checks.h"
// θ step 2 (#280), from the review: a constant named in a lambda that can capture it is the
// captured object where an lvalue is needed (its address, a reference to it), not a temporary
// ([basic.def.odr]/5, [expr.prim.lambda.capture]/8).
const int* addr(const int& r) { return &r; }
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  const int x = 5;
  auto g = [&] { return addr(x); };
  checks.fail_if("g-result", (g() != &x) ? true : false);
  auto h = [&]() -> const int& { return x; };
  checks.fail_if("h-result", (&h() != &x) ? true : false);
  auto p = [&] { return &x; };
  checks.fail_if("p-result", (p() != &x) ? true : false);
  auto q = [&] { return [&x] { return x; }(); };
  checks.fail_if("q-result", (q() != 5) ? true : false);
  auto v = [] { return x + 1; };  // no capture: its value
  const int final_status = v() == 6 ? 0 : 5;
  checks.check("v-result", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
