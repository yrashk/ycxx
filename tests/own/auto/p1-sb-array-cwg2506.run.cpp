// CHECKS: row-0 source-0-0 ptr
#include "../coverage-checks.h"
// [dcl.struct.bind]/1, CWG 2506: a by-value array binding gets its cv from its decl-specifiers.
// XFAIL: clang,gcc both keep the source array's const qualification.
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  const int source[1][2] = {{1, 2}};
  auto [row] = source;
  row[0] = 3;
  const int* const pointers[1] = {&source[0][0]};
  auto [ptr] = pointers;
  ptr += 1;
  checks.fail_if("row-0", bool(row[0] != 3));
  checks.fail_if("source-0-0", bool(source[0][0] != 1));
  checks.fail_if("ptr", bool(*ptr != 2));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
