// CHECKS: own-reference peer-reference peer-secondary peer-cross peer-mismatch peer-casts-own
#include "../coverage-checks.h"
// [expr.dynamic.cast], Itanium C++ ABI §2.9.5, §2.9.7, mixed-object ABI (DECISIONS §5.4): ycxx's
// casts to references pass `__dynamic_cast` the descriptors a Clang object defines or names, and
// find objects whose tables Clang emitted; Clang's cast finds an object whose table ycxx emitted.
// PEER: dynamic-cast-interop-peer.cpp
#include "dynamic-cast-interop.h"

int Local::id() const { return 1; }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Local local;
  Root& own = local;
  checks.check("own-reference", &dynamic_cast<Local&>(own) == &local);
  Root* remote = peer_make_remote();
  checks.check("peer-reference", dynamic_cast<Remote&>(*remote).id() == 2);
  Root* both = peer_make_both();
  checks.check("peer-secondary", dynamic_cast<const Both&>(*both).id() == 3);
  checks.check("peer-cross", dynamic_cast<Side&>(*both).tag == 5);
  checks.check("peer-mismatch", dynamic_cast<Local*>(remote) == nullptr && dynamic_cast<Both*>(remote) == nullptr);
  checks.check("peer-casts-own", peer_as_local(own) == &local && peer_as_local(*remote) == nullptr);
  peer_destroy(both);
  peer_destroy(remote);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
