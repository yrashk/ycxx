#include "base-object-variants-peer.h"
D::D() : A(3), d(a * 10) { log(90); }
D::D(int k) : B(k), d(k) { log(91); }
D::~D() { log(95); }
D* make_d() { return new D; }
D* make_d(int k) { return new D(k); }
D* copy_d(const D& d) { return new D(d); }
void destroy_d(D* d) { delete d; }
B* make_b_in_peer() { return new B; }
// Through the vbase offset in the table the object's vptr points to.
int peer_reads(B& b) {
  A& a = b;
  return a.a * 100 + b.x * 10 + b.b;
}
void destroy_b(B* b) { delete b; }
