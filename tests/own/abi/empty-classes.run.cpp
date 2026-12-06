// CHECKS: peer-e peer-calls-e
#include "../coverage-checks.h"
// #116: as Clang on arm64 macOS, an empty class passes and returns nothing, in both directions.
// XFAIL: gcc@darwin-arm64 GCC on Darwin passes empty classes, which Clang ignores; on x86-64 Linux they agree
// PEER: empty-classes-peer.cpp
// EXIT: 0
struct E {};
int peer_e(int a, E e, int b);
E peer_make_e(int);
int peer_calls_e();
int main_e(int a, E e, int b) { return a * 10 + b; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  E e;
  checks.fail_if("peer-e", (peer_e(1, e, 2) != 12) ? true : false);
  E f = peer_make_e(3);
  checks.fail_if("peer-calls-e", (peer_calls_e() != 12) ? true : false);
  (void)f;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
