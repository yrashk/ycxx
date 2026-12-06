// CHECKS: peer-read-pair peer-sum-second made-lo
#include "../coverage-checks.h"
// #1646: Itanium C++ ABI §5.1.5.5 unnamed nested class mangling (`Ut_`, `Ut0_`, `Ut1_`,
// shared counter with unnamed enum/union) and by-value/pointer layout interop with Clang.
// PEER: unnamed-member-peer.cpp
// EXIT: 0

struct Outer {
  enum { tag = 1 };
  struct {
    short lo, hi;
  } pair;
  struct {
    int x;
  } second;
};

int peer_read_pair(const decltype(Outer::pair)* p);
int peer_sum_second(decltype(Outer::second) s);
decltype(Outer::pair) peer_make_pair(short a, short b);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Outer o{{19, 23}, {7}};
  checks.fail_if("peer-read-pair", (peer_read_pair(&o.pair) != 42) ? true : false);
  checks.fail_if("peer-sum-second", (peer_sum_second(o.second) != 14) ? true : false);
  auto made = peer_make_pair(5, 8);
  checks.fail_if("made-lo", (made.lo != 5 || made.hi != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
