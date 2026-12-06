// CHECKS: default-initialized-value aggregate-initialized-value
#include "../../coverage-checks.h"
constexpr int mode() {
  if consteval { return 1; }
  else { return 2; }
}

static_assert(mode() == 1);

struct X { int value = mode(); };

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  X default_initialized;
  checks.fail_if("default-initialized-value", (default_initialized.value != 2) ? true : false);
  X aggregate_initialized{};
  checks.fail_if("aggregate-initialized-value", (aggregate_initialized.value != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
