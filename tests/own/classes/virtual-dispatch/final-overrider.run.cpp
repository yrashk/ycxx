// CHECKS: via-pointer-111 via-pointer-112 via-pointer-132 via-pointer-434 via-reference-111
// CHECKS: via-reference-112 via-reference-132 via-reference-434 via-middle-132 via-middle-434
// CHECKS: pc-f d-f
#include "../../coverage-checks.h"
// #309 [class.virtual]: a call through a pointer or reference to base calls the final overrider;
// overriders at several levels of a chain, and slots a derived class inherits without overriding.
// EXIT: 0

struct A {
  virtual int f() { return 1; }
  virtual int g() { return 10; }
  virtual int h() { return 100; }
};

struct B : A {
  int f() override { return 2; }
};

struct C : B {
  int g() override { return 30; }
};

struct D : C {
  virtual int f() { return 4; }
  int h() { return 400; }
};

int via_pointer(A* a) { return a->f() + a->g() + a->h(); }
int via_reference(A& a) { return a.f() + a.g() + a.h(); }
int via_middle(B& b) { return b.f() + b.g() + b.h(); }

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  A a;
  B b;
  C c;
  D d;
  checks.fail_if("via-pointer-111", (via_pointer(&a) != 111) ? true : false);
  checks.fail_if("via-pointer-112", (via_pointer(&b) != 112) ? true : false);
  checks.fail_if("via-pointer-132", (via_pointer(&c) != 132) ? true : false);
  checks.fail_if("via-pointer-434", (via_pointer(&d) != 434) ? true : false);
  checks.fail_if("via-reference-111", (via_reference(a) != 111) ? true : false);
  checks.fail_if("via-reference-112", (via_reference(b) != 112) ? true : false);
  checks.fail_if("via-reference-132", (via_reference(c) != 132) ? true : false);
  checks.fail_if("via-reference-434", (via_reference(d) != 434) ? true : false);
  checks.fail_if("via-middle-132", (via_middle(c) != 132) ? true : false);
  checks.fail_if("via-middle-434", (via_middle(d) != 434) ? true : false);
  C* pc = &d;
  checks.fail_if("pc-f", (pc->f() != 4 || pc->g() != 30 || pc->h() != 400) ? true : false);
  // A direct call on the object itself names the object's own class.
  checks.fail_if("d-f", (d.f() != 4 || c.f() != 2 || b.g() != 10) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
