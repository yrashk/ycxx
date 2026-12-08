// PEER: shared-primary-peer.cpp
// EXIT: 0
// CHECKS: direct-layout diamond-layout own-dispatch peer-dispatch
#include "../coverage-checks.h"
#include "shared-primary-peer.h"

// [class.virtual], [class.cdtor], Itanium C++ ABI §2.4 and §2.6.
int Root::first() { return 1; }
int Root::second() { return 2; }
int Left::first() { return left; }

int own_calls(Left& left, Right& right) { return 100 * right.first() + left.second(); }

int main() {
  ycxx_test::Checks<4> checks;
  Left direct;
  Root& direct_root = direct;
  checks.check("direct-layout", sizeof(Root) == sizeof(void*) && sizeof(Left) == 2 * sizeof(void*) &&
                               static_cast<void*>(&direct_root) == static_cast<void*>(&direct));

  Diamond own;
  Diamond* peer = make_diamond();
  Diamond* diamonds[] = {&own, peer};
  for (Diamond* diamond : diamonds) {
    Left& left = *diamond;
    Right& right = *diamond;
    Root& from_left = left;
    Root& from_right = right;
    checks.check("diamond-layout", sizeof(Diamond) == 4 * sizeof(void*) && &from_left == &from_right &&
                                   static_cast<void*>(&from_left) == static_cast<void*>(diamond) &&
                                   static_cast<void*>(&from_right) != static_cast<void*>(&right));
    checks.check("own-dispatch", own_calls(left, right) == 2357);
    checks.check("peer-dispatch", peer_calls(from_left) == 2357);
  }
  destroy_diamond(peer);
  checks.report();
  return checks.passed() ? 0 : 1;
}
