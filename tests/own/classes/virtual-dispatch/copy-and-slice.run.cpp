// CHECKS: call-29 call-14 sliced-who call-14-2 call-23 call-33
#include "../../coverage-checks.h"
// #309 [class.copy.ctor], [class.virtual]: the implicit copy constructor of a polymorphic class
// gives an object of the copied-to type; copying a D gives a D, and initializing a B from a D
// slices to a B whose virtual calls go to B.
// EXIT: 0

struct B {
  int v = 1;
  virtual int who() { return 10 + v; }
};

struct D : B {
  int w = 2;
  int who() override { return 20 + v + w; }
};

struct E : D {
  int who() override { return 30 + v + w; }
};

int call(B& b) { return b.who(); }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  D d;
  d.v = 4;
  d.w = 5;
  D copy = d;
  checks.fail_if("call-29", (call(copy) != 29) ? true : false);
  B sliced = d;
  checks.fail_if("call-14", (call(sliced) != 14) ? true : false);
  checks.fail_if("sliced-who", (sliced.who() != 14) ? true : false);
  B& ref = d;
  B fromref(ref);
  checks.fail_if("call-14-2", (call(fromref) != 14) ? true : false);
  E e;
  D mid = e;
  checks.fail_if("call-23", (call(mid) != 23) ? true : false);
  E ecopy(e);
  checks.fail_if("call-33", (call(ecopy) != 33) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
