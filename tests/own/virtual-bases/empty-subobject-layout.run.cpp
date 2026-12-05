// #2542 Itanium C++ ABI §2.4: a class's virtual bases bring their empty subobjects, and their
// data, to the class as a complete object (a member or an array element), but not as a base,
// where the most derived class places them. A later member of the same empty type, or a
// [[no_unique_address]] member ([dcl.attr.nouniqueaddr]), must not share their address
// ([intro.object]/10). Each size and offset matches the peer's: a member, a base, a nested
// virtual base, an empty or non-empty virtual base, a union member and an array.
// PEER: empty-subobject-layout-peer.cpp
// EXIT: 0
#include "empty-subobject-layout-peer.h"
LAYOUT(own_layout)
int main() {
  int own[96], peer[96];
  const int n = own_layout(own);
  if (peer_layout(peer) != n) return 100;
  for (int i = 0; i < n; ++i)
    if (own[i] != peer[i]) return 1 + i;
  return 0;
}
