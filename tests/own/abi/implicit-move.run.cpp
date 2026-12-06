// CHECKS: take g-v
#include "../coverage-checks.h"
// #244: a class whose implicit move constructor calls its subobjects' moves, by value across
// objects of ycxx and Clang (Itanium C++ ABI §3.1.2.3): it is passed and returned by address.
// PEER: implicit-move-peer.cpp
// EXIT: 0
struct D {
  int v = 0;
  D() {}
  D(D&& o) : v(o.v + 100) {}
  D(const D& o) : v(o.v) {}
};
struct H : D { int k = 7; D d; };

int take(H h);
H give();

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  H h;
  checks.fail_if("take", (take(static_cast<H&&>(h)) != 207) ? true : false);  // the argument is moved
  H g = give();
  checks.fail_if("g-v", (g.v != 100 || g.d.v != 100 || g.k != 9) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
