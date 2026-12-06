// CHECKS: twice peer-check
#include "../coverage-checks.h"
// The Itanium names of abbreviated function template specializations are those of the
// equivalent templates' ([dcl.fct]/22): `int twice(auto)` is `template <class T> int twice(T)`.
// The peer, compiled by Clang, calls them through declarations of its own.
// PEER: mangle-peer.cpp
template <class T> concept Small = sizeof(T) <= 4;
int twice(auto x) { return x + x; }
int small(Small auto x) { return x; }
int sum(auto... xs) { return (0 + ... + xs); }
struct S {
  int f(auto x) const { return int(x) * 3; }
};
template <class C> struct W {
  C add(auto x) const { return C(x) + 1; }
};
int peer_check();
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("twice", (twice(3) != 6 || small(2) != 2 || sum(1, 2) != 3 || S().f(1.0) != 3 || W<int>().add(1L) != 2) ? true : false);
  const int final_status = peer_check();
  checks.check("peer-check", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
// EXIT: 0
