#include "diamond-vtt-peer.h"
B::B() : A(2), b(a * 10) { log(30); }
B::~B() { log(40); }
E::E() : A(5), e(d + 1) { log(90); }
E::~E() { log(95); }
E* make_e() { return new E; }
void destroy_e(E* e) { delete e; }
int peer_reads(D& d) {
  B& b = d;
  C& c = d;
  A& through_b = b;
  A& through_c = c;
  return through_b.a * 1000 + through_c.a * 100 + (&through_b == &through_c ? 1 : 0);
}
