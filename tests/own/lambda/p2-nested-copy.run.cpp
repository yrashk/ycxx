// CHECKS: outer x-value snap
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: an inner lambda's by-copy capture of an entity the outer lambda captured by
// copy copies the outer closure's member, not the original variable ([expr.prim.lambda.capture]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int x = 1;
  auto outer = [=]() mutable {
    x += 10;
    auto inner = [x] { return x; };
    x += 100;
    return inner();
  };
  x = 1000;
  checks.fail_if("outer", (outer() != 11) ? true : false);
  checks.fail_if("x-value", (x != 1000) ? true : false);
  auto outer2 = [&x] { return [=] { return x; }; };
  auto snap = outer2();
  x = 5;
  checks.fail_if("snap", (snap() != 1000) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
