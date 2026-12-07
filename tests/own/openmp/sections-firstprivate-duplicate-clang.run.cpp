// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: sections-firstprivate-repeated-item

#include "../coverage-checks.h"
#include "sections-firstprivate-duplicate.h"

int main() {
    ycxx_test::Checks<1> checks;
    checks.check("sections-firstprivate-repeated-item", repeated_sections_item());
    checks.report();
    return checks.passed() ? 0 : 1;
}
