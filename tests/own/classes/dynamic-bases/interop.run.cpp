// #1154 Itanium C++ ABI §2.5.2, §2.9.5, §5.1.4.2, mixed-object ABI (DECISIONS §5.4): classes with
// several bases, tables and their this-adjusting entries split between this file and a Clang
// peer. The peer's dynamic_cast and typeid read the `__vmi_class_type_info` descriptors made
// here; the peer deletes objects made here through a secondary base, and its table for X uses the
// this-adjusting entry defined here with X::z.
// PEER: interop-peer.cpp
// EXIT: 0
#include "interop-peer.h"

int trace;
int A::a() { return 1; }
A::~A() { trace = trace * 10 + 1; }
int B::b() { return 2; }
B::~B() { trace = trace * 10 + 2; }
int C::b() { return 30 + y + z; }
int C::c() { return 7; }
C::~C() { trace = trace * 10 + 3; }
int F::a() { return 100 + e; }
int F::own() {
  C* c = this;
  A* a = this;
  B* b = this;
  return a->a() + c->c() + b->b();
}
int X::z() { return 20; }

int peer_check(B* b, A* a);
int peer_cast(B* b);
int peer_nonpublic(A* a);
B* peer_make_d();
void peer_delete(B* b);
int peer_g(G& g);
int peer_x();

int main() {
  C c;
  if (static_cast<B&>(c).b() != 39) return 1;
  if (peer_check(&c, &c) != 39 * 100 + 1) return 2;
  if (peer_cast(&c) != 1) return 3;
  B* d = peer_make_d();
  if (d->b() != 61) return 4;
  trace = 0;
  peer_delete(d);
  if (trace != 2) return 5;
  B* cb = new C;
  trace = 0;
  peer_delete(cb);  // C's deleting destructor through its secondary B table
  if (trace != 321) return 6;
  {
    F f;
    if (f.own() != 110 + 7 + 39) return 7;
    if (peer_nonpublic(f.as_a()) != 1) return 8;
  }
  G g;
  if (peer_g(g) != 904) return 9;
  if (peer_x() != 20) return 10;
  X x;
  Y& y = x;
  if (y.y() != 1 || x.z() != 20) return 11;
  return 0;
}
