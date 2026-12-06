// [class.union.anon]/1 and [expr.prim.id.general]/3
// CHECKS: shared-storage inner-storage inner-value outer-value wide-member
#include "../coverage-checks.h"

int main() {
  ycxx_test::Checks<5> checks;
  union { int count; long total; };
  checks.fail_if("shared-storage", static_cast<void*>(&count) != static_cast<void*>(&total));

  count = 12;
  int* outer_count = &count;
  {
    union { int count; };
    count = 7;
    checks.fail_if("inner-storage", &count == outer_count);
    checks.fail_if("inner-value", count != 7);
    checks.fail_if("outer-value", *outer_count != 12);
  }

  total = 35;
  checks.fail_if("wide-member", total != 35);
  checks.report();
  return checks.passed() ? 0 : 1;
}
