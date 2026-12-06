// CHECKS: sizeof-p sizeof-n sizeof-u peer-read
#include "../coverage-checks.h"
// #194: ycxx's sizeof agrees with the layout the peer's compiler uses for the same classes, and
// with ycxx's own back end: the peer reads members ycxx wrote, at the offsets it computes.
// PEER: sizeof-class-peer.cpp
// EXIT: 0
struct P { char c; int i; char d; };
struct N { P p; char c; long l; };
union U { char c; long l; int i[3]; };
unsigned long peer_size_p();
unsigned long peer_size_n();
unsigned long peer_size_u();
long peer_read(N* n);
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("sizeof-p", (sizeof(P) != peer_size_p()) ? true : false);
  checks.fail_if("sizeof-n", (sizeof(N) != peer_size_n()) ? true : false);
  checks.fail_if("sizeof-u", (sizeof(U) != peer_size_u()) ? true : false);
  N n;
  n.p.d = 3;
  n.c = 4;
  n.l = 5;
  checks.fail_if("peer-read", (peer_read(&n) != 345) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
