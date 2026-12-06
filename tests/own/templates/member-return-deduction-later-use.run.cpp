// CHECKS: direct indirect
#include "../coverage-checks.h"
// EXIT: 0

template<bool Enabled>
struct Counter {
  static long leaf(long value) {
    static_assert(Enabled, "leaf must be enabled");
    return value + 1L;
  }

  static long helper(long value) { return leaf(value); }
  static auto wrapper(long value) { return helper(value); }
};

static_assert(sizeof(Counter<true>::wrapper(0L)) == sizeof(long));

// In a resident session, add this address and update main after the type-only run.
long (*stored_wrapper)(long) = &Counter<true>::wrapper;

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  const long direct = Counter<true>::wrapper(1L);
  const long indirect = stored_wrapper(2L);
  checks.check("direct", bool(direct == 2L));
  checks.check("indirect", bool(indirect == 3L));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
