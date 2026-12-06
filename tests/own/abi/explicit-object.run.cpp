// CHECKS: s-kind peer
#include "../coverage-checks.h"
// #312: explicit object member functions are named `_ZNH <prefix> <name> E` and their
// parameters, the object's first, as Clang 23 and GCC 16 both name them. The Clang peer only
// declares them, so its calls link against the definitions this object has, an operator's by its
// arity with the object counted.
// PEER: explicit-object-peer.cpp
// EXIT: 0
struct S {
  int v;
  int get(this const S& self);
  int add(this S self, int x);
  int operator-(this const S& self);
  int operator+(this const S& self, int x);
  template <class Self> int kind(this Self&& self) { return self.v + (__is_same(Self, S&) ? 100 : 200); }
  // Operator templates name their <operator-name> (`ml`, `dv`), not `operator*`.
  template <class T> int operator*(this const S& self, T x) { return self.v * x; }
  template <class T> int operator/(T x) const { return v / x; }
};
int S::get(this const S& self) { return self.v; }
int S::add(this S self, int x) { return self.v + x; }
int S::operator-(this const S& self) { return -self.v; }
int S::operator+(this const S& self, int x) { return self.v + x; }

int peer();

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  S s{3};
  // The specializations the peer calls.
  checks.fail_if("s-kind", (s.kind() != 103 || S{4}.kind() != 204 || s * 2 != 6 || s / 3 != 1) ? true : false);
  const int final_status = peer();
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
