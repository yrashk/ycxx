// CHECKS: peer-read x-i peer-cap t-p
#include "../coverage-checks.h"
// #1747: members of an anonymous union share the union's offset in the enclosing class, as the
// Itanium layout of its unnamed member gives them; a Clang object reads and writes them.
// PEER: anonymous-abi-peer.cpp
#include "anonymous-abi-peer.h"
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  S x{};
  x.c = 1;
  x.i = 3;
  x.s = 4;
  checks.fail_if("peer-read", (peer_read(x) != 304) ? true : false);
  peer_write(x, 5, 6);
  checks.fail_if("x-i", (x.i != 5 || x.s != 6 || x.c != 1) ? true : false);
  T<char> t{};
  t.cap_ = 99;
  checks.fail_if("peer-cap", (peer_cap(t) != 99) ? true : false);
  peer_fill(t);
  checks.fail_if("t-p", (t.p != t.buf_ || t.size != 15 || t.buf_[0] != 'a' || t.p[14] != 'o' || t.buf_[15] != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
