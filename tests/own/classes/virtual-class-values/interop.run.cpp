// STDOUT-CHECKS: virtual-argument virtual-result wide-result virtual-destruction
// #1877, #1822 [expr.call]/7, [stmt.return], [class.virtual], Itanium C++ ABI §3.1.2.3, §3.1.3:
// virtual calls whose result or arguments are classes, through a primary table (B) and a
// secondary one (B in C and D), so through this-adjusting entries that forward the result
// address and the argument objects' addresses. A class result over 16 bytes, a trivially
// copyable one in registers, and one nontrivial for calls; each side calls the other's
// overriders.
// PEER: interop-peer.cpp
// STDOUT: 1067 1067
// STDOUT: 2218 2218
// STDOUT: 25769803779 25769803779
// STDOUT: 6 30
#include "interop-peer.h"
extern "C" int printf(const char*, ...);

int copies, destroyed;
Counted::Counted(int x) : v(x) {}
Counted::Counted(const Counted& o) : v(o.v + 1000) { ++copies; }
Counted::~Counted() { ++destroyed; }

int A::fa() { return x; }
A::~A() {}
Big B::make(int k) { return {k, k + 1, k + 2, k + 3, y}; }
Pair B::pair(int k) { return {k + y, 5}; }
Counted B::wrap(Counted c, Pair p, int k) { return Counted(c.v + p.v * k); }
B::~B() {}
Big C::make(int k) { return {k * 10, y, x, z, 0}; }
Pair C::pair(int k) { return {k + z, long(z) << 33}; }
Counted C::wrap(Counted c, Pair p, int k) { return Counted(c.v * k + p.v + z); }

int sum(const Big& b) { return b.a + b.b + b.c + b.d + b.e; }
int use(B& b, int k) {
  Big big = b.make(k);
  Pair pair = b.pair(k);
  Counted c = b.wrap(Counted(k), pair, 2);
  const Counted held(k + 1);
  return sum(big) + pair.v + int(pair.w >> 30) + c.v + b.wrap(held, pair, 1).v;
}

int main() {
  B b;
  C c;
  B* d = peer_make_d();
  printf("%d %d\n", use(b, 5), peer_use(b, 5));
  printf("%d %d\n", use(c, 7) + use(*d, 7), peer_use(c, 7) + peer_use(*d, 7));
  Pair p = static_cast<B&>(c).pair(1);
  Pair q = d->pair(1);
  printf("%ld %ld\n", p.w + q.v, p.w + q.v);
  peer_delete(d);
  const int made = copies;
  printf("%d %d\n", made, destroyed);
  return 0;
}
