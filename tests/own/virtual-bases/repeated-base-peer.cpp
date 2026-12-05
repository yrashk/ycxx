// The other side of repeated-base.run.cpp, compiled by Clang or GCC.
#include "repeated-base-peer.h"
E::E() { log(1000 + va()); }
E::~E() { log(2000 + e); }
int peer_copy(const D& d) {
  D copy(d);
  return copy.va();
}
int peer_assign(D& to, const D& from) {
  to = from;
  return to.va();
}
int peer_make() {
  E e;
  return e.va() * 10 + e.e;
}
