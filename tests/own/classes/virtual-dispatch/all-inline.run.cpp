// CHECKS: count-1 count-5 count-23 p-legs
#include "../../coverage-checks.h"
// #309 [class.virtual]: classes whose virtual functions are all defined inline in the class,
// declared in a named namespace and derived from across namespaces.
// EXIT: 0

namespace outer {
struct Animal {
  virtual int legs() { return 0; }
  virtual int noise() { return legs() + 1; }
};

struct Dog : Animal {
  int legs() override { return 4; }
};
}  // namespace outer

struct Bird : outer::Animal {
  int legs() override { return 2; }
  int noise() override { return 20 + outer::Animal::noise(); }
};

int count(outer::Animal& a) { return a.noise(); }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  outer::Animal a;
  outer::Dog d;
  Bird b;
  checks.fail_if("count-1", (count(a) != 1) ? true : false);
  checks.fail_if("count-5", (count(d) != 5) ? true : false);
  checks.fail_if("count-23", (count(b) != 23) ? true : false);
  outer::Animal* p = &d;
  checks.fail_if("p-legs", (p->legs() != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
