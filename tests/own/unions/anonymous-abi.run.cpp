// #1747: members of an anonymous union share the union's offset in the enclosing class, as the
// Itanium layout of its unnamed member gives them; a Clang object reads and writes them.
// PEER: anonymous-abi-peer.cpp
#include "anonymous-abi-peer.h"
int main() {
  S x{};
  x.c = 1;
  x.i = 3;
  x.s = 4;
  if (peer_read(x) != 304) return 1;
  peer_write(x, 5, 6);
  if (x.i != 5 || x.s != 6 || x.c != 1) return 2;
  T<char> t{};
  t.cap_ = 99;
  if (peer_cap(t) != 99) return 3;
  peer_fill(t);
  if (t.p != t.buf_ || t.size != 15 || t.buf_[0] != 'a' || t.p[14] != 'o' || t.buf_[15] != 0) return 4;
  return 0;
}
