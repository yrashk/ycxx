#include "vcall-peer.h"
int X::x() { return 10 + xv; }
X::~X() {}
int Y::y() { return 20 + yv; }
int Y::z() { return 30 + yv; }
Y::~Y() {}
V::V() { log(40 + x()); }
V::~V() { log(50 + y()); }
int V::vf() { return 60 + v; }
int A::f() { return 70 + a; }
A::~A() { log(80 + f()); }
Z::Z() { log(1000 + x() + z()); }
Z::~Z() { log(2000 + x()); }
int Z::x() { return 300 + zz; }
int Z::z() { return 400 + zz; }
W* peer_make_w() { return new W; }
Z* peer_make_z() { return new Z; }
void peer_destroy(V* v) { delete v; }
int peer_calls(A& a, V& v, Y& y) { return a.f() * 1000000 + v.x() * 1000 + y.y() + y.z(); }
