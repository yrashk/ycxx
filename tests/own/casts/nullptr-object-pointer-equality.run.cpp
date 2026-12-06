// CHECKS: local-null local-nonnull constant-null volatile-nonnull
#include "../coverage-checks.h"
using N = decltype(nullptr);

using Coverage = ycxx_test::Checks<4>;

int exercise(Coverage& checks) {
  int object = 0;
  int* nonnull = &object;
  int* null = nullptr;
  N n = nullptr;

  checks.check("local-null", !(!(null == n) || n != null));
  checks.check("local-nonnull", !(n == nonnull || !(nonnull != n)));

  const N constant = nullptr;
  volatile N observed = nullptr;
  checks.check("constant-null", !(!(constant == null) || observed != null));
  checks.check("volatile-nonnull", !(nonnull == observed || !(constant != nonnull)));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
