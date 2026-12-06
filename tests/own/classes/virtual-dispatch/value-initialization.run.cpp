// CHECKS: b1-a b2-a d1-a call-107 d2-a call-107-2 b d
#include "../../coverage-checks.h"
// #309 [dcl.init.general] (value-initialization), [class.default.ctor]: `T()` and `T{}` of a
// polymorphic class without a user-provided constructor zero-initialize members without an
// initializer, and the object still dispatches to its class.
// EXIT: 0

struct B {
  int a;
  int b = 7;
  virtual int sum() { return a + b; }
};

struct D : B {
  int c;
  int sum() override { return a + b + c + 100; }
};

int call(B& x) { return x.sum(); }

void scribble() {
  volatile int junk[32];
  for (int i = 0; i < 32; ++i) junk[i] = 0x5a5a + i;
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  scribble();
  B b1 = B();
  checks.fail_if("b1-a", (b1.a != 0 || b1.b != 7) ? true : false);
  scribble();
  B b2 = B{};
  checks.fail_if("b2-a", (b2.a != 0 || call(b2) != 7) ? true : false);
  scribble();
  D d1 = D();
  checks.fail_if("d1-a", (d1.a != 0 || d1.c != 0 || d1.b != 7) ? true : false);
  checks.fail_if("call-107", (call(d1) != 107) ? true : false);
  scribble();
  D d2{};
  checks.fail_if("d2-a", (d2.a != 0 || d2.c != 0) ? true : false);
  checks.fail_if("call-107-2", (call(d2) != 107) ? true : false);
  checks.fail_if("b", (B().sum() != 7) ? true : false);
  checks.fail_if("d", (D{}.sum() != 107) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
