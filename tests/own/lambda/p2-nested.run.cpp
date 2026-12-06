// CHECKS: outer outer2 minus deep
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a lambda inside a lambda; the inner one captures through the outer one,
// which captures implicitly because of its capture-default ([expr.prim.lambda.capture]).
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int x = 1, y = 2;
  auto outer = [&] {
    auto inner = [&] { x += 10; return y; };
    return inner();
  };
  checks.fail_if("outer", (outer() != 2 || x != 11) ? true : false);
  auto outer2 = [=] {
    auto inner = [y] { return y * 100; };
    return inner() + x;
  };
  checks.fail_if("outer2", (outer2() != 211) ? true : false);
  auto curry = [](int a) { return [a](int b) { return a - b; }; };
  auto minus = curry(10);
  checks.fail_if("minus", (minus(3) != 7) ? true : false);
  auto deep = [&] { return [&] { return [&] { return x + y; }(); }(); };
  checks.fail_if("deep", (deep() != 13) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
