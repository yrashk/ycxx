// CHECKS: trace-1234 trace-3421
#include "../../coverage-checks.h"
// #1154 [class.cdtor], [class.base.init]: with several dynamic bases, each base's constructor
// and destructor sees its own class through every vptr, and the derived class's constructor
// installs its primary and secondary tables before its members are initialized; bases are
// constructed in declaration order and destroyed in reverse.
// EXIT: 0

int trace;
void log(int v) { trace = trace * 10 + v; }

struct A {
  A() { log(who()); }
  virtual ~A() { log(who()); }
  virtual int who() { return 1; }
};
struct B {
  B() { log(id()); }
  virtual ~B() { log(id()); }
  virtual int id() { return 2; }
};
struct Member {
  int seen;
  explicit Member(B& b) : seen(b.id()) {}
};
struct C : A, B {
  Member m{*this};
  C() { log(who()); log(id()); }
  ~C() override { log(who()); log(id()); }
  int who() override { return 3; }
  int id() override { return 4; }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  {
    C c;
    checks.fail_if("trace-1234", (trace != 1234 || c.m.seen != 4) ? true : false);
    trace = 0;
  }
  checks.fail_if("trace-3421", (trace != 3421) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
