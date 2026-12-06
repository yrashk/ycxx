// CHECKS: x-a sizeof-table found pr-hi
#include "../coverage-checks.h"
// Local classes (#117), spec-only: an unnamed class defined in a block declares objects through the
// declarators that follow its class-specifier, including a const array with an aggregate
// initializer whose bound is deduced ([class.local], [class.pre], [dcl.init.aggr]).
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  struct { int a; } x{1};
  checks.fail_if("x-a", (x.a != 1) ? true : false);
  const struct {
    int e;
    int v;
  } table[] = {{1, 10}, {2, 20}, {3, 30}};
  checks.fail_if("sizeof-table", (sizeof(table) / sizeof(table[0]) != 3) ? true : false);
  int found = 0;
  for (auto const& row : table)
    if (row.e == 2) found = row.v;
  checks.fail_if("found", (found != 20) ? true : false);
  struct { int lo, hi; } r{4, 9}, *pr = &r;
  checks.fail_if("pr-hi", (pr->hi - pr->lo != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
