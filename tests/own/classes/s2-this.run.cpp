// CHECKS: b-value b-steps b-is c-is b-self c-self
#include "../coverage-checks.h"
// δ s2 (#86): `this`: its value is the object's address, `this->m` and `(*this).m`, returning
// `this` to chain calls, a parameter that hides a member ([expr.prim.this], [class.this]).
// EXIT: 0
struct Builder {
  int value;
  int steps;

  Builder* add(int value) {
    this->value += value;  // the parameter hides the member
    (*this).steps++;
    return this;
  }
  Builder* times(int k) {
    value *= k;
    steps++;
    return this;
  }
  bool is(Builder* other) { return this == other; }
  Builder* self() { return this; }
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Builder b = {0, 0};
  b.add(2)->times(5)->add(1);
  checks.fail_if("b-value", (b.value != 11) ? true : false);
  checks.fail_if("b-steps", (b.steps != 3) ? true : false);
  checks.fail_if("b-is", (!b.is(&b)) ? true : false);
  Builder c = b;
  checks.fail_if("c-is", (c.is(&b)) ? true : false);
  checks.fail_if("b-self", (b.self() != &b) ? true : false);
  checks.fail_if("c-self", (c.self()->value != 11) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
