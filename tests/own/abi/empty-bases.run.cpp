// CHECKS: peer-empty-bases peer-empty-base-data peer-make-x1 peer-make-x2 peer-make-x3
// CHECKS: peer-stack-slots peer-calls-main
#include "../coverage-checks.h"
// #641: classes whose only content is empty bases, and classes with empty bases and data members,
// passed and returned by value across objects of this compiler and Clang, both ways. On x86-64
// Linux an empty class with empty bases is NO_CLASS (AMD64 psABI §3.2.3; Itanium C++ ABI §3.1.3)
// and takes no register or stack slot, as a plain empty class does; an empty base adds nothing to
// a class with data.
// XFAIL: gcc@darwin-arm64 GCC on Darwin passes empty classes, which Clang ignores; on x86-64 Linux they agree
// PEER: empty-bases-peer.cpp
// EXIT: 0
struct E {};
struct F {};
struct D1 : E {};                        // one empty base
struct D2 : E, F {};                     // two empty bases
struct D4 : D1 {};                       // an empty base of an empty base
struct X1 : E { int a; };                // an empty base and an int
struct X2 : E, F { double d; long n; };  // empty bases, SSE and INTEGER eightbytes
struct X3 : E { long a, b, c; };         // an empty base, over 16 bytes

int peer_d(int a, D1, int b, D2, int c, D4, int d);
D1 peer_make_d1(int);
D2 peer_make_d2(int);
D4 peer_make_d4(int);
int peer_x(X1 x1, X2 x2, X3 x3, int b);
X1 peer_make_x1(int);
X2 peer_make_x2(int);
X3 peer_make_x3(int);
long peer_many(D1, long a, D2, long b, D4, long c, long d, long e, long f, D1, long g, long h);
int peer_calls_main();

int main_d(int a, D1, int b, D2, int c, D4, int d) { return a * 1000 + b * 100 + c * 10 + d; }
D2 main_make_d2(int) { return {}; }
int main_x(X1 x1, X2 x2, X3 x3, int b) {
  return x1.a + int(x2.d * 2) * 10 + int(x2.n) * 100 + int(x3.a + x3.b + x3.c) * 1000 + b * 10000;
}
X2 main_make_x2(int v) {
  X2 x;
  x.d = v + 0.5;
  x.n = v * 2;
  return x;
}
long main_many(D1, long a, D2, long b, D4, long c, long d, long e, long f, D1, long g, long h) {
  return a + b * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000 + g * 1000000 + h * 10000000;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("peer-empty-bases", peer_d(1, D1{}, 2, D2{}, 3, D4{}, 4) != 1234);
  D1 d1 = peer_make_d1(1);
  D2 d2 = peer_make_d2(2);
  D4 d4 = peer_make_d4(3);
  (void)d1, (void)d2, (void)d4;
  X1 x1;
  x1.a = 1;
  X2 x2;
  x2.d = 1;
  x2.n = 3;
  X3 x3;
  x3.a = 1, x3.b = 2, x3.c = 4;
  checks.fail_if("peer-empty-base-data", peer_x(x1, x2, x3, 5) != 57321);
  checks.fail_if("peer-make-x1", peer_make_x1(7).a != 7);
  X2 r2 = peer_make_x2(3);
  checks.fail_if("peer-make-x2", r2.d != 3.5 || r2.n != 6);
  X3 r3 = peer_make_x3(5);
  checks.fail_if("peer-make-x3", r3.a != 5 || r3.b != 6 || r3.c != 7);
  checks.fail_if("peer-stack-slots", peer_many(D1{}, 1, D2{}, 2, D4{}, 3, 4, 5, 6, D1{}, 7, 8) != 87654321);
  checks.fail_if("peer-calls-main", peer_calls_main() != 0);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
