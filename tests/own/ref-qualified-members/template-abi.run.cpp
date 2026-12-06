// CHECKS: native-select static-cast-16 peer-select static-cast-42 fixture-call-native peer-pick
// CHECKS: fixture-peer
#include "../coverage-checks.h"
// [dcl.fct], [temp.inst]; Itanium ref-qualifier mangling of class template members.
// PEER: template-abi-peer.cpp
// EXIT: 0
namespace fixture {
template <class T>
struct Native {
  T value;
  int select(int adjustment) & { return value + adjustment; }
  int select(int adjustment) const && { return value + adjustment + 10; }
};

template <class T>
struct Peer {
  T value;
  int select(int adjustment) &;
  int select(int adjustment) const &&;
  template <class U>
  int pick(U adjustment) &;
  template <class U>
  int pick(U adjustment) &&;
};
int call_native();
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  fixture::Native<int> native{1};
  const fixture::Native<int> constant{2};
  checks.fail_if("native-select", (native.select(3) != 4) ? true : false);
  checks.fail_if("static-cast-16", (static_cast<const fixture::Native<int>&&>(constant).select(4) != 16) ? true : false);
  fixture::Peer<int> peer{4};
  const fixture::Peer<int> constant_peer{5};
  checks.fail_if("peer-select", (peer.select(6) != 30) ? true : false);
  checks.fail_if("static-cast-42", (static_cast<const fixture::Peer<int>&&>(constant_peer).select(7) != 42) ? true : false);
  checks.fail_if("fixture-call-native", (fixture::call_native() != 0) ? true : false);
  checks.fail_if("peer-pick", (peer.pick(1L) != 45) ? true : false);
  checks.fail_if("fixture-peer", (fixture::Peer<int>{2}.pick(3L) != 55) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
