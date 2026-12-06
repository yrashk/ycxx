// CHECKS: c-value c-peek
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: `[this]` captures the object by reference: members named in the lambda
// are accessed through the captured `this`, read and written ([expr.prim.lambda.capture],
// [expr.prim.this], [class.mfct.non.static]).
struct Counter {
  int value;
  int step;
  void bump() { [this] { value += step; }(); }
  int peek() {
    auto get = [this] { return this->value * 10 + step; };
    value = 4;
    return get();
  }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Counter c{1, 2};
  c.bump();
  checks.fail_if("c-value", (c.value != 3) ? true : false);
  checks.fail_if("c-peek", (c.peek() != 42) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
