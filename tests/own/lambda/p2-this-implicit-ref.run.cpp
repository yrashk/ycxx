// CHECKS: b-scale b-v
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: with the capture-default `&`, naming a non-static member in the lambda
// implicitly captures `this` ([expr.prim.lambda.capture], [expr.prim.id.general]).
struct Box {
  int v;
  int scale(int k) {
    auto f = [&] { return v * k; };
    v = 5;
    return f();
  }
  void reset() { [&] { v = 0; }(); }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Box b{2};
  checks.fail_if("b-scale", (b.scale(3) != 15) ? true : false);
  b.reset();
  checks.fail_if("b-v", (b.v != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
