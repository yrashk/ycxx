// CHECKS: b-g peer
#include "../coverage-checks.h"
// #2181 [expr.prim.id.general]/2, Itanium C++ ABI §5.1.6
// A member template's trailing `decltype` that names a member without an object is written as
// `(*this).name`, `dt de fpT 4base`; `this->base` is `pt fpT 4base`. The peer, compiled by the
// oracle, calls these specializations by name. A member function call is not here: GCC and Clang
// write it differently (#2190).
// PEER: this-symbols-peer.cpp
int h(int i) { return i + 1; }

struct B {
  int base = 1;
  template <class A> auto g(A a) -> decltype(h(a) + base) { return h(a) + base; }
  template <class A> auto t(A a) -> decltype(h(a) + this->base) { return h(a) + base; }
};

template <class K> struct C {
  K base = 2;
  template <class A> auto g(A a) -> decltype(h(a) + base) { return h(a) + base; }
  template <class A> auto t(A a) -> decltype(this->base + a) { return base + a; }
};

long peer();

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  B b;
  C<int> c;
  checks.fail_if("b-g", (b.g(1) != 3 || b.t(1) != 3 || c.g(1) != 4 || c.t(1) != 3) ? true : false);
  const int final_status = peer() == 3 + 3 + 4 + 3 ? 0 : 2;
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
