// CHECKS: add v-value deref sum q-x none
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: the parameter-declaration-clause of a lambda-declarator: values,
// references, pointers, class objects ([expr.prim.lambda.general], [dcl.fct]).
struct P { int x; int y; };

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  auto add = [](int a, int b) { return a + b; };
  checks.fail_if("add", (add(2, 3) != 5) ? true : false);
  auto bump = [](int& r) { r += 10; };
  int v = 1;
  bump(v);
  checks.fail_if("v-value", (v != 11) ? true : false);
  auto deref = [](const int* p) { return *p; };
  checks.fail_if("deref", (deref(&v) != 11) ? true : false);
  auto sum = [](P p) { return p.x + p.y; };
  checks.fail_if("sum", (sum(P{4, 5}) != 9) ? true : false);
  auto swapxy = [](P& p) { int t = p.x; p.x = p.y; p.y = t; };
  P q{1, 2};
  swapxy(q);
  checks.fail_if("q-x", (q.x != 2 || q.y != 1) ? true : false);
  auto none = []() { return 3; };
  checks.fail_if("none", (none() != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
