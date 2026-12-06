// CHECKS: peer-derived-construction peer-derived-fields peer-derived-destruction
// CHECKS: peer-base-construction peer-base-destruction local-base-read local-base-lifetime
// CHECKS: peer-parameterized-construction peer-copy-construction peer-copy-base-member
// CHECK-XFAIL: peer-copy-base-member ycxx #2712 base-object copy leaves the nonvirtual base member uninitialized
#include "../coverage-checks.h"
// #1780 Itanium C++ ABI §2.5.2, §2.6.1, §2.9.5, §5.1.4.3: a class with a direct virtual base
// defines its complete-object and base-object constructors and destructors and its table with the
// vbase offset. A Clang class that derives from it calls the base-object entries with its VTT,
// and Clang code reads an object built here through the vbase offset. Its type information is
// checked by a thrown object in tests/unit/pipeline/linux_local_unwind.
// PEER: base-object-variants-peer.cpp
// EXIT: 0
#include "base-object-variants-peer.h"
int trace[32];
int n;
void log(int v) { trace[n++] = v; }
B::B() : A(7), b(a + x) { log(70); }
B::B(int k) : A(k + 1), b(k) { log(71); }
B::B(const B& other) : X(other), A(other.a + 1), b(other.b + 1) { log(72); }
B::~B() { log(80 + a); }

template <class... T> int expect(T... want) {
  const int w[] = {want...};
  const int count = n;
  n = 0;
  if (int(sizeof...(want)) != count) return 1;
  for (int i = 0; i < count; ++i)
    if (trace[i] != w[i]) return 1;
  return 0;
}

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  int r = 0;
  // The peer's D constructs A with its own initializer; B's base-object constructor skips it.
  D* d = make_d();
  if (checks.fail_if("peer-derived-construction", expect(13, 50, 70, 90) != 0)) r |= 1;
  A& a = *d;
  if (checks.fail_if("peer-derived-fields", a.a != 3 || d->b != 5 || d->d != 30 || peer_reads(*d) != 325)) r |= 2;
  destroy_d(d);
  if (checks.fail_if("peer-derived-destruction", expect(95, 83, 60, 23) != 0)) r |= 4;
  B* b = make_b_in_peer();
  if (checks.fail_if("peer-base-construction", expect(17, 50, 70) || peer_reads(*b) != 729)) r |= 8;
  destroy_b(b);
  if (checks.fail_if("peer-base-destruction", expect(87, 60, 27) != 0)) r |= 16;
  {
    B local;
    if (checks.fail_if("local-base-read", peer_reads(local) != 729)) r |= 32;
  }
  if (checks.fail_if("local-base-lifetime", expect(17, 50, 70, 87, 60, 27) != 0)) r |= 64;
  // Each constructor has its own base-object entry: the peer's D(int) calls B(int)'s, and its
  // implicit copy constructor calls B's copy constructor's. Neither runs A's initializer here.
  d = make_d(4);
  if (checks.fail_if("peer-parameterized-construction", expect(11, 50, 71, 91) || d->a != 1 || d->b != 4 || d->d != 4)) r |= 128;
  d->x = 42;
  D* copy = copy_d(*d);
  if (checks.fail_if("peer-copy-construction", n != 1 || trace[0] != 72 || copy->a != 1 || copy->b != 5 || copy->d != 4)) r |= 256;
  checks.check("peer-copy-base-member", copy->x == 42);
  n = 0;
  destroy_d(copy);
  destroy_d(d);
  n = 0;
  return r;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return (status || !checks.passed()) ? 1 : 0;
}
