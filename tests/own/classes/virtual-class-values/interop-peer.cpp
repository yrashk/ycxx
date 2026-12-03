// Peer of interop.run.cpp, compiled by Clang.
#include "interop-peer.h"
Big D::make(int k) { return {k, u, x, y, 9}; }
Pair D::pair(int k) { return {k * 3, long(u) << 33}; }
Counted D::wrap(Counted c, Pair p, int k) { return Counted(c.v - p.v + k + u); }
int peer_use(B& b, int k) {
  Big big = b.make(k);
  Pair pair = b.pair(k);
  Counted c = b.wrap(Counted(k), pair, 2);
  const Counted held(k + 1);
  return sum(big) + pair.v + int(pair.w >> 30) + c.v + b.wrap(held, pair, 1).v;
}
B* peer_make_d() { return new D; }
void peer_delete(B* b) { delete b; }
