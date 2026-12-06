// CHECKS: trace-23 read-7 trace-14 read-7-2 read-8 read-56 read-5
#include "../../coverage-checks.h"
// #309 [class.default.ctor], [class.base.init]: implicit default constructors with default member
// initializers and user-provided constructors with an explicit base initializer leave a
// polymorphic object that dispatches to its own class.
// EXIT: 0

int trace;

struct B {
  int x = 7;
  int y;
  B() : y(1) { trace = trace * 10 + 1; }
  B(int v) : y(v) { trace = trace * 10 + 2; }
  virtual int get() { return x + y; }
};

struct D : B {
  int z;
  D() : B(3), z(40) { trace = trace * 10 + 3; }
  D(int v) : z(v) { trace = trace * 10 + 4; }
  int get() override { return x + y + z; }
};

// Implicit default constructors throughout.
struct P {
  int a = 5;
  virtual int get() { return a; }
};

struct Q : P {
  int b = 6;
  int get() override { return a * 10 + b; }
};

int read(B& b) { return b.get(); }
int read(P& p) { return p.get(); }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  D d;
  checks.fail_if("trace-23", (trace != 23) ? true : false);
  checks.fail_if("read-7", (read(d) != 7 + 3 + 40) ? true : false);
  trace = 0;
  D e(100);
  checks.fail_if("trace-14", (trace != 14) ? true : false);
  checks.fail_if("read-7-2", (read(e) != 7 + 1 + 100) ? true : false);
  B b;
  checks.fail_if("read-8", (read(b) != 8) ? true : false);
  Q q;
  checks.fail_if("read-56", (read(q) != 56) ? true : false);
  P p;
  checks.fail_if("read-5", (read(p) != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
