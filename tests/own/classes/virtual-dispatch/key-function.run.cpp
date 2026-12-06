// CHECKS: call-all-1 call-all-2 call-all-2-2 b-plain d-plain p-plain
#include "../../coverage-checks.h"
// #309 [class.virtual], [class.mfct]: virtual member functions defined out of class (the first
// non-inline, non-pure one is the key function), mixed with inline ones, and overriders defined
// out of class.
// EXIT: 0

struct Base {
  virtual int inline_first() { return 1; }
  virtual int key();
  virtual int other();
  int plain();
};

int Base::key() { return 10; }
int Base::other() { return 100 + key(); }
int Base::plain() { return inline_first() + key(); }

struct Derived : Base {
  int key() override;
  int inline_first() override { return 2; }
};

int Derived::key() { return 20; }

struct MoreDerived : Derived {
  int other() override;
};

int MoreDerived::other() { return 300 + Base::other(); }

int call_all(Base& b) { return b.inline_first() + b.key() + b.other(); }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Base b;
  Derived d;
  MoreDerived m;
  checks.fail_if("call-all-1", (call_all(b) != 1 + 10 + 110) ? true : false);
  checks.fail_if("call-all-2", (call_all(d) != 2 + 20 + 120) ? true : false);
  checks.fail_if("call-all-2-2", (call_all(m) != 2 + 20 + 420) ? true : false);
  checks.fail_if("b-plain", (b.plain() != 11) ? true : false);
  checks.fail_if("d-plain", (d.plain() != 22) ? true : false);
  Base* p = &m;
  checks.fail_if("p-plain", (p->plain() != 22) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
