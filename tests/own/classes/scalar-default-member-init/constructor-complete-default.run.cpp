// CHECKS: defaults-value explicit-value-value aggregate-value
#include "../../coverage-checks.h"
// [class.mem.general]: the written default is a complete-class context.
constexpr int seed = 5;

struct Record {
  int value = seed;
  static constexpr int seed = 42;

  Record() noexcept;
  explicit Record(int replacement) noexcept : value(replacement) {}
};

Record::Record() noexcept {}

struct Aggregate {
  int value = seed;
  static constexpr int seed = 42;
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Record defaults;
  Record explicit_value(17);
  Aggregate aggregate{};
  checks.fail_if("defaults-value", bool(defaults.value != 42));
  checks.fail_if("explicit-value-value", bool(explicit_value.value != 17));
  checks.fail_if("aggregate-value", bool(aggregate.value != 42));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
