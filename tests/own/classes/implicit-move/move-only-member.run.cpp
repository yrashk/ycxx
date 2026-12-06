// CHECKS: moved-guard-value origin-guard-value
#include "../../coverage-checks.h"
struct Guard {
  int value;
  Guard(int n) noexcept : value(n) {}
  Guard(const Guard&) = delete;
  Guard(Guard&& other) noexcept : value(other.value) { other.value = 0; }
};

struct Owner { Guard guard; };

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Owner origin{Guard(17)};
  Owner moved(static_cast<Owner&&>(origin));
  checks.fail_if("moved-guard-value", bool(moved.guard.value != 17));
  checks.fail_if("origin-guard-value", bool(origin.guard.value != 0));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
