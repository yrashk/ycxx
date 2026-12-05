// #1780 Itanium C++ ABI §2.5.3, §2.6, §5.1.4.5: a user class derives from one side of a Clang
// diamond whose virtual base is polymorphic, as `struct Count : std::ostream` does. Its table
// group, VTT and construction table let Clang's base constructor call its own `put` while it runs,
// Clang code call `put` and `sync` through the bases' tables (`sync` through a virtual thunk),
// and Clang's `delete` through the virtual base run its destructor.
// PEER: stream-like-peer.cpp
// XFAIL: ycxx tables, vcall offsets and virtual thunks of polymorphic virtual bases (#1780)
// EXIT: 0
#include "stream-like-peer.h"
int trace[32];
int n;
void log(int v) { trace[n++] = v; }
Count::Count() { log(50); }
Count::~Count() { log(51); }
int Count::put(int c) { return c + 200 + width; }
int Count::sync() { return int(state) * 10 + width; }

template <class... T> int expect(T... want) {
  const int w[] = {want...};
  if (int(sizeof...(want)) != n) return 1;
  for (int i = 0; i < n; ++i)
    if (trace[i] != w[i]) return 1;
  n = 0;
  return 0;
}

int main() {
  int r = 0;
  {
    // Os's constructor calls Os::put, not Count::put ([class.cdtor]/4).
    Count c;
    if (expect(130, 50)) r |= 1;
    if (peer_write(c, 1) != 204 || peer_sync(c) != 13) r |= 2;
    Os& os = c;
    Base& base = c;
    if (os.put(2) != 205 || base.sync() != 13) r |= 4;
  }
  if (expect(51, 31, 10)) r |= 8;
  Count* made = peer_make_count();
  if (expect(130, 50) || made->put(3) != 206) r |= 16;
  peer_destroy(made);
  if (expect(51, 31, 10)) r |= 32;
  return r;
}
