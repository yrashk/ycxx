// CHECKS: peer-get peer-base-3 peer-base-100
#include "../../coverage-checks.h"
// #1153 [temp.inst], Itanium C++ ABI §5.2.3: each unit that uses a specialization emits its table,
// RTTI and members weakly, and the linker keeps one of each.
// PEER: template-two-units-peer.cpp
// EXIT: 0

template <class T> struct Base {
  Base() {}
  virtual ~Base() { value = 0; }
  virtual T get() const { return value; }
  virtual int out() const;
  T value = 3;
};
template <class T> int Base<T>::out() const { return 100; }

template <class T> struct Derived : Base<T> {
  Derived() {}
  ~Derived() {}
  T get() const override { return this->value + T(10); }
};

int peer_get(const Base<int>&);
int peer_out(const Base<int>&);
Base<int>& peer_base();
Base<int>& peer_derived();

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Base<int> b;
  Derived<int> d;
  checks.fail_if("peer-get", (peer_get(b) != 3 || peer_get(d) != 13 || peer_out(d) != 100) ? true : false);
  checks.fail_if("peer-base-3", (peer_base().get() != 3 || peer_derived().get() != 13) ? true : false);
  const int final_status = peer_base().out() == 100 && peer_derived().out() == 100 ? 0 : 3;
  checks.check("peer-base-100", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
