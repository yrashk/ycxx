// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: assume-clang-return

#include "assume-host-return.h"
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<1> checks;
    checks.check("assume-clang-return", assumed_return() == 7);
    checks.report();
    return checks.passed() ? 0 : 1;
}
