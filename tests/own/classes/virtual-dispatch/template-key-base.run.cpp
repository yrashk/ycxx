// CHECKS: call there-unused there-key
#include "../../coverage-checks.h"
// #1153: the table of an ordinary class with a key function names members of its class template
// specialization base that nothing else in the unit uses ([temp.inst], Itanium C++ ABI §5.2.3).
// PEER: template-key-base-peer.cpp
// EXIT: 0

template <class T> struct Base {
  virtual ~Base() {}
  virtual int unused() { return int(sizeof(T)); }
  virtual int key() { return 0; }
};
struct Derived : Base<short> {
  Derived();
  int key() override;
};
int Derived::key() { return 5; }

int call(Base<short>&);          // the peer's
Base<short>& made_by_peer();

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Base<short> here;
  checks.fail_if("call", bool(call(here) != 2 + 0));
  Base<short>& there = made_by_peer();
  checks.check("there-unused", bool(there.unused() == 2));
  checks.check("there-key", bool(there.key() == 5));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
