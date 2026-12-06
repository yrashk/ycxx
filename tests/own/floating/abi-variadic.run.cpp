// CHECKS: s-value peer-vsum-2 peer-vsum-0 m-value
#include "../coverage-checks.h"
// [expr.call]/12, [conv.fpprom], [cstdarg.syn]: variadic callees in the peer read with va_arg
// what the test passes through an ellipsis: float arguments arrive promoted to double, and more
// than eight floating arguments, interleaved with integers (Apple arm64 puts every argument
// matched by ... on the stack).
// PEER: abi-variadic-peer.cpp
// EXIT: 0
double peer_vsum(int n, ...);
double peer_vmixed(const char* kinds, ...);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  float f = 0.25f;
  double s = peer_vsum(10, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.5);
  checks.fail_if("s-value", (s != 55.5) ? true : false);
  checks.fail_if("peer-vsum-2", (peer_vsum(3, f, f, 1.5f) != 2.0) ? true : false);
  checks.fail_if("peer-vsum-0", (peer_vsum(0) != 0) ? true : false);
  // i: int, d: double, l: long long, L: long double; weighted by position.
  double m = peer_vmixed("idldLdi", 1, 0.5, 2LL, f, 0.125L, 3.0, 4);
  checks.fail_if("m-value", (m != 1 + 2 * 0.5 + 3 * 2 + 4 * 0.25 + 5 * 0.125 + 6 * 3.0 + 7 * 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
