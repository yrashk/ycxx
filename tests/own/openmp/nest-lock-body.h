#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    omp_nest_lock_t lock;
    omp_init_nest_lock(&lock);
    const int level1 = omp_test_nest_lock(&lock);
    omp_set_nest_lock(&lock);
    const int level3 = omp_test_nest_lock(&lock);
    omp_unset_nest_lock(&lock);
    omp_unset_nest_lock(&lock);
    omp_unset_nest_lock(&lock);
    checks.check("nest-lock-depth", level1 == 1 && level3 == 3);

    int actual_threads = 0;
    int errors = 0;
    int updated = 0;
#pragma omp parallel num_threads(4)
    {
        if (omp_get_thread_num() == 0) actual_threads = omp_get_num_threads();
        for (int i = 0; i < 64; ++i) {
            omp_set_nest_lock(&lock);
            omp_set_nest_lock(&lock);
            if (omp_test_nest_lock(&lock) != 3) ++errors;
            ++updated;
            omp_unset_nest_lock(&lock);
            omp_unset_nest_lock(&lock);
            omp_unset_nest_lock(&lock);
        }
    }
    checks.check("nest-lock-team-contention", actual_threads > 0 && updated == 64 * actual_threads && errors == 0);

    int child = -1;
    omp_set_nest_lock(&lock);
#pragma omp task if(0) shared(lock,child)
    {
        child = omp_test_nest_lock(&lock);
        if (child) omp_unset_nest_lock(&lock);
    }
    const int owner = omp_test_nest_lock(&lock);
    omp_unset_nest_lock(&lock);
    omp_unset_nest_lock(&lock);
#ifdef NEST_LOCK_CLANG
    checks.check("nest-lock-owner", child == 2 && owner == 2);
#else
    checks.check("nest-lock-owner", child == 0 && owner == 2);
#endif

    omp_destroy_nest_lock(&lock);
    omp_init_nest_lock(&lock);
    const int reinitialized = omp_test_nest_lock(&lock);
    omp_unset_nest_lock(&lock);
    omp_destroy_nest_lock(&lock);
    checks.check("nest-lock-reinitialize", reinitialized == 1);
    checks.report();
    return checks.passed() ? 0 : 1;
}
