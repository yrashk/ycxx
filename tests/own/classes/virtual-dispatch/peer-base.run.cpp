// CHECKS: d-seen-in-ctor drive-150 drive-4 trace-121 drive-150-2 trace-21
#include "../../coverage-checks.h"
// #309 [class.virtual], [class.cdtor], mixed-object ABI (DECISIONS §5.4): the peer (Clang) defines
// the base's key function, its other out-of-line virtuals and its constructor and destructor; this
// file derives from it, constructs a Derived, and passes it to the peer's `drive(Base&)`.
// PEER: peer-base-peer.cpp
// EXIT: 0

int trace;

struct Base {
  int scale;
  Base(int s);
  virtual ~Base();
  virtual int key();
  virtual int twice();
  virtual int label() { return 7; }
  int seen_in_ctor = 0;
};

int drive(Base& b);

struct Derived : Base {
  int bonus = 50;
  Derived() : Base(3) {}
  ~Derived() override { trace = trace * 10 + 2; }
  int key() override { return 100 + bonus; }
  int label() override { return 9; }
};

struct Leaf : Derived {
  int twice() override { return 1; }
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  {
    Derived d;
    // The peer's Base constructor records label() as seen during construction: Base's own, 7.
    checks.fail_if("d-seen-in-ctor", (d.seen_in_ctor != 7) ? true : false);
    // drive: key() * 100 + twice() * 10 + label(); Base::twice() returns 2 * key() % 10.
    checks.fail_if("drive-150", (drive(d) != 150 * 100 + 0 * 10 + 9) ? true : false);
    Base b(4);
    checks.fail_if("drive-4", (drive(b) != 4 * 100 + 8 * 10 + 7) ? true : false);
    trace = 0;
  }
  // b's destructor (peer, appends 1), then d's: Derived (2) then Base (1).
  checks.fail_if("trace-121", (trace != 121) ? true : false);
  trace = 0;
  {
    Leaf l;
    checks.fail_if("drive-150-2", (drive(l) != 150 * 100 + 1 * 10 + 9) ? true : false);
    trace = 0;
  }
  checks.fail_if("trace-21", (trace != 21) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
