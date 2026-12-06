// CHECKS: changed changed-zero
#include "../coverage-checks.h"
// [dcl.type.cv]: const objects can have writable mutable subobjects.
struct Counter {
    mutable int count;
    int tick() const { return ++count; }
};
struct Nest { Counter counters[2]; };

const Nest global = {{{0}, {1}}};
const Nest zero = {};
struct Frozen { int value; };
extern const Frozen ordinary = {3};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    global.counters[1].count += 1;
    int changed = global.counters[1].tick();
    int changed_zero = zero.counters[0].tick();
    checks.check("changed", bool(changed == ordinary.value));
    checks.check("changed-zero", bool(changed_zero == 1));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
