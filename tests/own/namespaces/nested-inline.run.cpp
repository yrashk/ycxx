// CHECKS: x-y-k x-k x-m x-z-n x-y-z-n
#include "../coverage-checks.h"
// #153, ι (#337): `namespace a::inline b` (C++20, [namespace.def]/2, /7): only `b` is inline, so
// its members are members of `a` for lookup; `a` itself is not.
// EXIT: 0
namespace x::inline y { int k() { return 100; } }
namespace x { int m() { return k(); } }
namespace x::inline y::z { int n() { return 7; } }
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("x-y-k", (x::y::k() != 100) ? true : false);
  checks.fail_if("x-k", (x::k() != 100) ? true : false);
  checks.fail_if("x-m", (x::m() != 100) ? true : false);
  checks.fail_if("x-z-n", (x::z::n() != 7) ? true : false);
  checks.fail_if("x-y-z-n", (x::y::z::n() != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
