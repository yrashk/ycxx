// Peer of interop.run.cpp, compiled by Clang.
#include "interop-peer.h"
#include <typeinfo>
#include <cstring>
int D::b() { return 50 + e + 1; }
int G::b() { return 900 + D::y; }
int Y::y() { return 1; }
Y::~Y() {}
int Z::z() { return 2; }
Z::~Z() {}
void X::key() {}
int peer_check(B* b, A* a) { return b->b() * 100 + a->a(); }
// ycxx's RTTI: a downcast and a cross cast from the secondary base, and the dynamic type's name.
int peer_cast(B* b) {
  C* c = dynamic_cast<C*>(b);
  if (!c || c->z != 5) return 0;
  if (std::strcmp(typeid(*b).name(), "1C") != 0) return 0;
  A* a = dynamic_cast<A*>(b);
  return a == static_cast<A*>(c);
}
int peer_nonpublic(A* a) {
  // F's C base is protected: no cast through it from outside reaches F.
  return dynamic_cast<F*>(a) == nullptr && std::strcmp(typeid(*a).name(), "1F") == 0;
}
B* peer_make_d() { return new D; }
void peer_delete(B* b) { delete b; }
int peer_g(G& g) {
  C& c = g;
  D& d = g;
  B& b1 = c;
  B& b2 = d;
  if (b1.b() != b2.b() || dynamic_cast<G*>(&b1) != &g || dynamic_cast<G*>(&b2) != &g) return -1;
  return b1.b();
}
// Clang's table for X names ycxx's this-adjusting entry for X::z.
int peer_x() {
  X x;
  Z& z = x;
  return z.z();
}
