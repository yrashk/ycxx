// CHECKS: m-run p-value copy-run trace
#include "../../coverage-checks.h"
// #309 [class.virtual], [class.mem]: a non-polymorphic class holding polymorphic member objects;
// the members dispatch through references, and their destructors run in reverse order.
// EXIT: 0

int trace;

struct Part {
  int id;
  Part(int i) : id(i) {}
  virtual ~Part() { trace = trace * 10 + id; }
  virtual int value() { return id; }
};

struct Gear : Part {
  Gear() : Part(2) {}
  int value() override { return id * 100; }
};

struct Machine {
  int serial = 9;
  Part first{1};
  Gear second;
  int total(Part& p, Part& q) { return p.value() + q.value() + serial; }
  int run() { return total(first, second); }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  {
    Machine m;
    checks.fail_if("m-run", (m.run() != 1 + 200 + 9) ? true : false);
    Part& p = m.second;
    checks.fail_if("p-value", (p.value() != 200) ? true : false);
    Machine copy = m;
    checks.fail_if("copy-run", (copy.run() != 210) ? true : false);
    trace = 0;
  }
  // copy destroyed first (2 then 1), then m (2 then 1).
  checks.fail_if("trace", (trace != 2121) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
