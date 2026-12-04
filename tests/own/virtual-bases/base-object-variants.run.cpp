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
  if (int(sizeof...(want)) != n) return 1;
  for (int i = 0; i < n; ++i)
    if (trace[i] != w[i]) return 1;
  n = 0;
  return 0;
}

int main() {
  int r = 0;
  // The peer's D constructs A with its own initializer; B's base-object constructor skips it.
  D* d = make_d();
  if (expect(13, 50, 70, 90)) r |= 1;
  A& a = *d;
  if (a.a != 3 || d->b != 5 || d->d != 30 || peer_reads(*d) != 325) r |= 2;
  destroy_d(d);
  if (expect(95, 83, 60, 23)) r |= 4;
  B* b = make_b_in_peer();
  if (expect(17, 50, 70) || peer_reads(*b) != 729) r |= 8;
  destroy_b(b);
  if (expect(87, 60, 27)) r |= 16;
  {
    B local;
    if (peer_reads(local) != 729) r |= 32;
  }
  if (expect(17, 50, 70, 87, 60, 27)) r |= 64;
  // Each constructor has its own base-object entry: the peer's D(int) calls B(int)'s, and its
  // implicit copy constructor calls B's copy constructor's. Neither runs A's initializer here.
  d = make_d(4);
  if (expect(11, 50, 71, 91) || d->a != 1 || d->b != 4 || d->d != 4) r |= 128;
  D* copy = copy_d(*d);
  if (n != 1 || trace[0] != 72 || copy->a != 1 || copy->b != 5 || copy->x != 2 || copy->d != 4) r |= 256;
  n = 0;
  destroy_d(copy);
  destroy_d(d);
  n = 0;
  return r;
}
