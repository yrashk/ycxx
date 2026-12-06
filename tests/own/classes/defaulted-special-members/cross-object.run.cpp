// CHECKS: s-a n-c-v peer-first peer-volatile peer-sum
#include "../../coverage-checks.h"
// #157 [class.temporary]: ycxx and Clang agree on how classes with defaulted special members are
// passed and returned. cross-object-layout.run.cpp compares their layouts.
// PEER: cross-object-peer.cpp
// EXIT: 0
#include "cross-object.hpp"

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Triple t{};
  t.a = 3;
  t.b = 4;
  Triple s = peer_swap(t);
  checks.fail_if("s-a", (s.a != 4 || s.b != 3 || t.a != 3) ? true : false);
  Indirect i(5);
  // One copy for the argument and one for the result.
  Indirect n = peer_next(i);
  checks.fail_if("n-c-v", (n.c.v != 7 || n.pad != 6 || i.c.v != 5) ? true : false);
  MayThrow m;
  m.a = 4;
  checks.fail_if("peer-first", (peer_first(m, 2) != 42) ? true : false);
  checks.fail_if("peer-volatile", (peer_volatile(Volatile(6)).x != 7) ? true : false);
  const int final_status = peer_sum(i) == 11 ? 0 : 22;
  checks.check("peer-sum", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
