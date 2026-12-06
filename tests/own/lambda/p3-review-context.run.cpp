// CHECKS: g-result f-result u outer o2 v-value
#include "../coverage-checks.h"
// θ step 3 (#281), from the review: a generic lambda's specialization sees what its definition
// saw: the constant a name denotes there (not a shadowed one gone out of scope), a block-scope
// alias, a local named in an unevaluated operand, and an enclosing generic lambda's template
// parameter and parameter ([basic.scope.block], [expr.prim.lambda.closure]/7, [temp.inst]).
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  const int k = 1;
  { const int k = 5; (void)k; }
  auto g = [](auto x) { return x + k; };
  checks.fail_if("g-result", (g(0) != 1) ? true : false);
  using I = long;
  auto f = [](auto x) { I y = x; return sizeof(y); };
  checks.fail_if("f-result", (f(4) != sizeof(long)) ? true : false);
  int v = 3;
  long w = 1;
  auto u = [](auto x) { return sizeof(v) + sizeof(decltype(w)) + x; };
  checks.fail_if("u", (u(0) != sizeof(int) + sizeof(long)) ? true : false);
  auto outer = []<class T>(T x) { return [x](auto y) { T z = y; return z + x; }; };
  checks.fail_if("outer", (outer(1)(2L) != 3) ? true : false);
  auto o2 = [](auto x) { return [](auto y) { return sizeof(x) + y; }; };
  checks.fail_if("o2", (o2('a')(1) != 2) ? true : false);
  const int final_status = v + int(w) == 4 ? 0 : 6;
  checks.check("v-value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
