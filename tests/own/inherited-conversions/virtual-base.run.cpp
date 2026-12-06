// CHECKS: i-value io io-2 n-value m-value d
#include "../coverage-checks.h"
// [class.conv.fct]/9, [class.member.lookup]/6, [class.mi]/4: a conversion function of a virtual
// base is found once however many paths reach it, and one declared in a class on one path
// dominates the virtual base's. The call's object is the virtual base subobject (#1891), shaped
// like basic_ios under basic_istream, basic_ostream and basic_iostream.
// PEER: virtual-base-peer.cpp
// EXIT: 0
#include "virtual-base-peer.h"
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  I& i = make_i();
  checks.fail_if("i-value", (!i) ? true : false);
  IO& io = make_io();
  checks.fail_if("io", (!io) ? true : false);
  io.v = 0;
  checks.fail_if("io-2", (io) ? true : false);
  int n = io;
  checks.fail_if("n-value", (n != 0) ? true : false);
  D& d = make_d();
  int m = d;
  checks.fail_if("m-value", (m != 40) ? true : false);
  checks.fail_if("d", (!d) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
