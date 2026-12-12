// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// CHECKS: sections-firstprivate-task-original sections-firstprivate-orphan-original

#include "../coverage-checks.h"
#include "sections-firstprivate-bound.h"

int main() {
    ycxx_test::Checks<2> checks;
    checks.check("sections-firstprivate-task-original", independent_sections_copies());
    checks.check("sections-firstprivate-orphan-original", orphaned_sections_copy());
    checks.report();
    return checks.passed() ? 0 : 1;
}
