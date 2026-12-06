// CHECKS: values-0 values-1 values-2 values-3
#include "../coverage-checks.h"
// [expr.prim.lambda.general]/1: use a closure as std::sort's comparator.
// Use arithmetic for the magnitudes while the full draft example awaits <cmath> (#349).
#include <algorithm>

void sort_by_magnitude(float* values, unsigned count) {
  std::sort(values, values + count, [](float a, float b) {
    return (a < 0 ? -a : a) < (b < 0 ? -b : b);
  });
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  float values[] = {3, -4, -1, 2};
  sort_by_magnitude(values, 4);
  checks.check("values-0", bool(values[0] == -1));
  checks.check("values-1", bool(values[1] == 2));
  checks.check("values-2", bool(values[2] == 3));
  checks.check("values-3", bool(values[3] == -4));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
