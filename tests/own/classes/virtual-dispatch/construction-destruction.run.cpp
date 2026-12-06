// CHECKS: trace-112 b-who trace-3 trace-211
#include "../../coverage-checks.h"
// #309 [class.cdtor]: a virtual call during a base constructor or destructor body, directly or
// through a member function, calls the version of the class under construction or destruction.
// EXIT: 0

int trace;

struct Base {
  Base() { trace = trace * 10 + who(); helper(); }
  virtual ~Base() { trace = trace * 10 + who(); helper(); }
  virtual int who() { return 1; }
  void helper() { trace = trace * 10 + who(); }
};

struct Middle : Base {
  Middle() { trace = trace * 10 + who(); }
  ~Middle() override { trace = trace * 10 + who(); }
  int who() override { return 2; }
};

struct Leaf : Middle {
  int who() override { return 3; }
  void probe() { trace = trace * 10 + who(); }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  {
    Leaf l;
    checks.fail_if("trace-112", (trace != 112) ? true : false);
    trace = 0;
    l.probe();
    Base& b = l;
    checks.fail_if("b-who", (b.who() != 3) ? true : false);
    checks.fail_if("trace-3", (trace != 3) ? true : false);
    trace = 0;
  }
  checks.fail_if("trace-211", (trace != 211) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
