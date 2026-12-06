// CHECKS: use-base r-value trace
#include "../../coverage-checks.h"
// #309 [class.virtual], mixed-object ABI (DECISIONS §5.4): this file defines a polymorphic base
// with an out-of-line key function; the peer (Clang) defines a derived class overriding it and
// constructs one, calling back into `use_base` here, which makes the virtual calls.
// PEER: peer-derived-peer.cpp
// EXIT: 0

struct Base {
  int seed = 3;
  virtual int key();
  virtual int scaled(int k) { return k * seed; }
  virtual ~Base() {}
};

struct Derived : Base {
  int extra;
  Derived(int e);
  int key() override;
  int scaled(int k) override;
  ~Derived() override;
};

int trace;

int Base::key() { return 1; }

int use_base(Base& b) { return b.key() * 1000 + b.scaled(10); }

int run_peer_derived(int e);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Base b;
  checks.fail_if("use-base", (use_base(b) != 1030) ? true : false);
  // The peer's Derived: key() == 2 + extra, scaled(k) == k + extra + Base::scaled(k);
  // its destructor appends 5 to trace, and use_base's result is returned.
  int r = run_peer_derived(4);
  checks.fail_if("r-value", (r != 6 * 1000 + (10 + 4 + 30)) ? true : false);
  checks.fail_if("trace", (trace != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
