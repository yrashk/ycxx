// CHECKS: address-0 address-0-address address-0-0 address-1
#include "../coverage-checks.h"
// [stmt.expand]/6. Each expanded body owns its own static local.
// XFAIL: ycxx Static locals need separate expansion-instance entities (#325, #80).
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int* address[2]{};
  template for (constexpr int value : {0, 1}) {
    static int slot = value;
    address[value] = &slot;
  }
  checks.fail_if("address-0", bool(!address[0] || !address[1]));
  checks.fail_if("address-0-address", bool(address[0] == address[1]));
  checks.fail_if("address-0-0", bool(*address[0] != 0));
  checks.fail_if("address-1", bool(*address[1] != 1));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
