// CHECKS: trace-21 l-id trace-21-2 r-id-5 trace-321 r-id-1 trace-7 r-id-2 trace-8 trace-1
#include "../../coverage-checks.h"
// #309 [class.dtor], [class.virtual]: destroying a derived automatic object runs the derived
// destructor body, then the base's; an implicit destructor overrides a virtual base destructor;
// `virtual ~B() = default;`, `virtual ~B() {}`, and an out-of-class `B::~B() {}`.
// EXIT: 0

int trace;

struct Defaulted {
  virtual ~Defaulted() = default;
  virtual int id() { return 1; }
};

struct Braced {
  virtual ~Braced() {}
  virtual int id() { return 2; }
};

struct OutOfClass {
  virtual ~OutOfClass();
  virtual int id() { return 3; }
};

OutOfClass::~OutOfClass() { trace = trace * 10 + 1; }

struct Middle : OutOfClass {
  ~Middle() override { trace = trace * 10 + 2; }
  int id() override { return 4; }
};

// The implicit destructor of Leaf is virtual: it overrides Middle's.
struct Leaf : Middle {
  int id() override { return 5; }
};

struct Last : Leaf {
  ~Last() { trace = trace * 10 + 3; }
};

struct FromDefaulted : Defaulted {
  ~FromDefaulted() { trace = trace * 10 + 7; }
};

struct FromBraced : Braced {
  ~FromBraced() { trace = trace * 10 + 8; }
};

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  { Middle m; }
  checks.fail_if("trace-21", (trace != 21) ? true : false);
  trace = 0;
  { Leaf l; checks.fail_if("l-id", (l.id() != 5) ? true : false); }
  checks.fail_if("trace-21-2", (trace != 21) ? true : false);
  trace = 0;
  {
    Last x;
    OutOfClass& r = x;
    checks.fail_if("r-id-5", (r.id() != 5) ? true : false);
  }
  checks.fail_if("trace-321", (trace != 321) ? true : false);
  trace = 0;
  { FromDefaulted d; Defaulted& r = d; checks.fail_if("r-id-1", (r.id() != 1) ? true : false); }
  checks.fail_if("trace-7", (trace != 7) ? true : false);
  trace = 0;
  { FromBraced b; Braced& r = b; checks.fail_if("r-id-2", (r.id() != 2) ? true : false); }
  checks.fail_if("trace-8", (trace != 8) ? true : false);
  trace = 0;
  { OutOfClass o; }
  checks.fail_if("trace-1", (trace != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
