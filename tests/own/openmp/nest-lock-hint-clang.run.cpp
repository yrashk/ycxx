// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: nest-lock-hinted-owner

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    omp_nest_lock_t lock;
    int child = -1;
    omp_init_nest_lock_with_hint(&lock, omp_sync_hint_contended);
    omp_set_nest_lock(&lock);
#pragma omp task if(0) shared(lock,child)
    {
        child = omp_test_nest_lock(&lock);
        if (child) omp_unset_nest_lock(&lock);
    }
    omp_unset_nest_lock(&lock);
    omp_destroy_nest_lock(&lock);
    ycxx_test::Checks<1> checks;
    checks.check("nest-lock-hinted-owner", child == 2);
    checks.report();
    return checks.passed() ? 0 : 1;
}
