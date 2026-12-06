// REQUIRES: linux
// PARITY: by design: glibc assert macro
// CHECKS: extension-glibc-assert-active

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>

#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<1> checks;
    int evaluated = 0;
    assert(++evaluated == 1);
    checks.check("extension-glibc-assert-active", evaluated == 1);
    checks.report();
    return checks.passed() ? 0 : 1;
}
