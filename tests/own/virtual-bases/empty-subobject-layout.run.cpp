// CHECKS: peer-layout own
#include "../coverage-checks.h"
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
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int own[96], peer[96];
  const int n = own_layout(own);
  checks.fail_if("peer-layout", (peer_layout(peer) != n) ? true : false);
  for (int i = 0; i < n; ++i)
    checks.fail_if("own", (own[i] != peer[i]) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
