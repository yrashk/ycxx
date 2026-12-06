// CHECKS: peer-no-data-classes peer-stack-slots peer-calls-main
#include "../coverage-checks.h"
// #641: classes that hold no data but are not empty classes ([class.prop]): two subobjects of one
// empty base (two bytes), empty members, an array of empty classes, a member of such a class and a
// union of an empty class. On x86-64 Linux each is NO_CLASS (AMD64 psABI §3.2.3) and takes no
// register or stack slot, as GCC and Clang agree; across objects of this compiler and Clang.
// XFAIL: gcc@darwin-arm64 GCC on Darwin passes empty classes, which Clang ignores; on x86-64 Linux they agree
// PEER: empty-members-peer.cpp
// EXIT: 0
struct E {};
struct A : E {};
struct B : E {};
struct D3 : A, B {};     // two E subobjects
struct W : E { E e; };   // an empty base and an empty member
struct R1 { E e[2]; };   // an array of empty classes
struct R3 { W w; };      // a member that holds no data
union U { E e; };        // a union of an empty class

int peer_n(int a, D3, int b, W, int c, R1, int d, R3, int e, U, int f);
D3 peer_make_d3(int);
W peer_make_w(int);
R1 peer_make_r1(int);
long peer_stack(long a, long b, long c, long d, long e, long f, D3, long g, W, long h, R1);
int peer_calls_main();

int main_n(int a, D3, int b, W, int c, R1, int d, R3, int e, U, int f) {
  return a * 100000 + b * 10000 + c * 1000 + d * 100 + e * 10 + f;
}
W main_make_w(int) { return {}; }
long main_stack(long a, long b, long c, long d, long e, long f, D3, long g, W, long h, R1) {
  return a + b * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000 + g * 1000000 + h * 10000000;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("peer-no-data-classes", peer_n(1, D3{}, 2, W{}, 3, R1{}, 4, R3{}, 5, U{}, 6) != 123456);
  (void)peer_make_d3(0);
  (void)peer_make_w(0);
  (void)peer_make_r1(0);
  checks.fail_if("peer-stack-slots", peer_stack(1, 2, 3, 4, 5, 6, D3{}, 7, W{}, 8, R1{}) != 87654321);
  checks.fail_if("peer-calls-main", peer_calls_main() != 0);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
