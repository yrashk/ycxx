// CHECKS: reference-read reference-write multiple-reference-captures
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a simple-capture `& identifier` captures by reference: the lambda sees later
// changes to the variable and its changes reach the variable, without `mutable`
// ([expr.prim.lambda.capture]).
using Coverage = ycxx_test::Checks<3>;

int exercise(Coverage& checks) {
  int x = 5;
  auto get = [&x] { return x; };
  x = 50;
  checks.check("reference-read", !(get() != 50));
  auto inc = [&x] { ++x; };
  inc();
  inc();
  checks.check("reference-write", !(x != 52));
  int a = 1, b = 2;
  auto swap = [&a, &b] { int t = a; a = b; b = t; };
  swap();
  checks.check("multiple-reference-captures", !(a != 2 || b != 1));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
