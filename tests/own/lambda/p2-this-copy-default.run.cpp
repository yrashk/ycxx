// CHECKS: s-run s-m
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: `[=, this]` captures locals by copy and the object through `this`, so
// members are shared with the object while locals are copies ([expr.prim.lambda.capture]).
struct S {
  int m;
  int run() {
    int local = 1;
    auto f = [=, this] { m += local; return local; };
    local = 100;
    int r = f();
    return r * 100 + m;
  }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  S s{7};
  checks.fail_if("s-run", (s.run() != 108) ? true : false);
  checks.fail_if("s-m", (s.m != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
