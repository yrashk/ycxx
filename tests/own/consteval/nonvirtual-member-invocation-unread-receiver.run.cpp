// CHECKS: read-without-object-state first-get static-cast true
#include "../coverage-checks.h"
// [expr.const.core], [expr.call], [expr.ref]
struct Instance {
    int value;

    consteval int get() const { return 7; }
};

int read_without_object_state(Instance object) {
    return object.get();
}

struct Static {
    int value;

    static consteval int get() { return 11; }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    checks.fail_if("read-without-object-state", (read_without_object_state({42}) != 7) ? true : false);

    Static first{42};
    Static second{19};
    checks.fail_if("first-get", (first.get() != 11) ? true : false);
    checks.fail_if("static-cast", ((static_cast<void>(0), first).get() != 11) ? true : false);
    checks.fail_if("true", ((true ? first : second).get() != 11) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
