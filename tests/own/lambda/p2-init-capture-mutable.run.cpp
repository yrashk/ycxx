// CHECKS: next gen seed
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: an init-capture with no counterpart outside the lambda, kept as closure
// state that a `mutable` lambda updates between calls ([expr.prim.lambda.capture],
// [expr.prim.lambda.closure]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  auto next = [n = 0]() mutable { return ++n; };
  next();
  next();
  checks.fail_if("next", (next() != 3) ? true : false);
  int seed = 10;
  auto gen = [cur = seed, step = 5]() mutable { int r = cur; cur += step; return r; };
  checks.fail_if("gen", (gen() != 10 || gen() != 15 || gen() != 20) ? true : false);
  checks.fail_if("seed", (seed != 10) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
