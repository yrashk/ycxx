// CHECKS: p-value-37 p-value-2 p-value-m
#include "../coverage-checks.h"
// [expr.add], [expr.eq]: a stored row-end address in the linked executable (#111).
constexpr int m[2][2] = {{13, 37}, {83, 109}};
extern constexpr const int* row_end = m[0] + 2;
const int* const volatile* saved = &row_end;

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  const int* p = *saved;
  checks.check("p-value-37", bool(p[-1] == 37));
  checks.check("p-value-2", bool(p - m[0] == 2));
  checks.check("p-value-m", bool(p == m[1]));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
