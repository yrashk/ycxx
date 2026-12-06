// CHECKS: run-3 run-9 run-84 p-next p-step
#include "../../coverage-checks.h"
// #309 [class.abstract], [class.virtual]: pure virtual functions in an abstract base, overridden
// in concrete derived classes; the abstract class is used only as a base, pointer and reference.
// EXIT: 0

struct Counter {
  virtual int next() = 0;
  virtual int step() = 0;
  virtual ~Counter() {}
  int twice() { return next() + next(); }
};

struct Linear : Counter {
  int value = 0;
  int step() override { return 1; }
  int next() override { value += step(); return value; }
};

struct ByThree : Linear {
  int step() override { return 3; }
};

// An abstract class derived from an abstract class keeps an inherited pure virtual.
struct Half : Counter {
  int next() override { return 40 + step(); }
};

struct Whole : Half {
  int step() override { return 2; }
};

int run(Counter& c) { return c.twice(); }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Linear l;
  ByThree t;
  Whole w;
  checks.fail_if("run-3", (run(l) != 3) ? true : false);
  checks.fail_if("run-9", (run(t) != 9) ? true : false);
  checks.fail_if("run-84", (run(w) != 84) ? true : false);
  Counter* p = &t;
  checks.fail_if("p-next", (p->next() != 9) ? true : false);
  checks.fail_if("p-step", (p->step() != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
