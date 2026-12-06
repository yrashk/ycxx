// CHECKS: choose-16 choose-27 choose-26 safe
#include "../coverage-checks.h"
// [conv.fctptr], [expr.type], [over.ics.rank]
using Safe = int(int) noexcept;
using Plain = int(int);
int choose(Safe* callback) { return callback(4) + 11; }
int choose(Plain* callback) { return callback(4) + 21; }
int safe(int value) noexcept { return value + 1; }
int plain(int value) { return value + 2; }
static_assert(__is_same(decltype(true ? &safe : &plain), Plain*));
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    Plain* weakened = &safe;
    checks.check("choose-16", bool(choose(&safe) == 16));
    checks.check("choose-27", bool(choose(&plain) == 27));
    checks.check("choose-26", bool(choose(weakened) == 26));
    checks.check("safe", bool(&safe == weakened));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
