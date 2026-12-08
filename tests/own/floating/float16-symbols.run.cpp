// CHECKS: tag over-nonnull from-peer-nonnull peer
#include "../coverage-checks.h"
// #351: `_Float16` in symbols is `DF16_` (Itanium C++ ABI §5.1.5.2, `DF <number> _`), as GCC and
// Clang mangle it. The peer, compiled by the host compiler, declares what this object defines and
// defines what it declares. No binary16 value crosses the boundary, only pointers and int results.
// PEER: float16-symbols-peer.cpp
template <class T> int tag();
template <> int tag<_Float16>() { return 1; }
template <> int tag<const _Float16*>() { return 2; }
int over(_Float16*) { return 3; }
int over(float*) { return 4; }
int over(double*) { return 5; }

int from_peer(_Float16*, _Float16**);
int peer();

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("tag", (tag<_Float16>() + tag<const _Float16*>() != 3) ? true : false);
  checks.fail_if("over-nonnull", (over((_Float16*)nullptr) != 3) ? true : false);
  checks.fail_if("from-peer-nonnull", (from_peer(nullptr, nullptr) != 6) ? true : false);
  const int final_status = peer();
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
