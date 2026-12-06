// CHECKS: peer-select static-cast fixture-call-native
#include "../coverage-checks.h"
// PEER: ref-qualified-abi-peer.cpp
// EXIT: 0
namespace fixture {
struct Native {
  int value;
  int select(int adjustment) &;
  int select(int adjustment) const &&;
};

struct Peer {
  int value;
  int select(int adjustment) &;
  int select(int adjustment) const &&;
};

int Native::select(int adjustment) & { return value + adjustment; }
int Native::select(int adjustment) const && { return value + adjustment + 10; }
int call_native();
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  fixture::Peer peer{4};
  const fixture::Peer constant{5};
  checks.fail_if("peer-select", (peer.select(6) != 30) ? true : false);
  checks.fail_if("static-cast", (static_cast<const fixture::Peer&&>(constant).select(7) != 42) ? true : false);
  checks.fail_if("fixture-call-native", (fixture::call_native() != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
