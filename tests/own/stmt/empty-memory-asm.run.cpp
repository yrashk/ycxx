// CHECKS: selected-ok skipped-ok
#include "../coverage-checks.h"
// [dcl.asm]/1, GNU extended asm memory clobber
int update(bool checkpoint, int& before, int& after) {
  before += 2;
  if (checkpoint) {
    asm volatile("" ::: "memory");
    after += before;
  } else {
    after -= before;
  }
  return after;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int before = 3;
  int after = 10;
  int selected = update(true, before, after);
  bool selected_ok = selected == 15 && before == 5 && after == 15;

  int skipped = update(false, before, after);
  bool skipped_ok = skipped == 8 && before == 7 && after == 8;
  checks.check("selected-ok", bool(selected_ok));
  checks.check("skipped-ok", bool(skipped_ok));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
