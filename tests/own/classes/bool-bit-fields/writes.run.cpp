// CHECKS: initial positive negative cleared
// EXIT: 0
// [class.bit], [conv.bool]. Both even inputs must become true before packing.
#include "../../coverage-checks.h"
#include "flags.h"

void change(Flags *p, int active, int armed) {
    p->active = active;
    p->armed = armed;
}

int main() {
    ycxx_test::Checks<4> checks;
    Flags f{true, false, true, false, true};
    checks.check("initial", f.guard && !f.active && f.ready && !f.armed && f.sticky);
    change(&f, 2, 0);
    checks.check("positive", f.guard && f.active && f.ready && !f.armed && f.sticky);
    change(&f, 0, -8);
    checks.check("negative", f.guard && !f.active && f.ready && f.armed && f.sticky);
    change(&f, 0, 0);
    checks.check("cleared", f.guard && !f.active && f.ready && !f.armed && f.sticky);
    checks.report();
    return checks.passed() ? 0 : 1;
}
