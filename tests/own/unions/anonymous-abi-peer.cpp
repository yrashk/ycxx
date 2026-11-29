#include "anonymous-abi-peer.h"
int peer_read(const S& x) { return x.i * 100 + x.s; }
void peer_write(S& x, int i, short s) {
  x.i = i;
  x.s = s;
}
unsigned long peer_cap(const T<char>& t) { return t.cap_; }
void peer_fill(T<char>& t) {
  for (int k = 0; k < 15; ++k) t.buf_[k] = char('a' + k);
  t.buf_[15] = 0;
  t.p = t.buf_;
  t.size = 15;
}
