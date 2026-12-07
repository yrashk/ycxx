// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: array-initialization array-index-preserved array-locks-independent array-locks-released

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    omp_lock_t* locks = new omp_lock_t[4];
    int initialized[4] = {};
    bool contexts[4] = {};
    int i = 73;
#pragma omp parallel for schedule(static) private(i)
    for (i = 0; i < 4; ++i) {
        omp_init_lock(&locks[i]);
        ++initialized[i];
        contexts[i] = omp_get_num_threads() == team && omp_get_level() == 1;
    }
    bool all_initialized = true;
    bool correct_team = true;
    for (int j = 0; j < 4; ++j) {
        all_initialized = all_initialized && initialized[j] == 1;
        correct_team = correct_team && contexts[j];
    }
    checks.check("array-initialization", all_initialized && correct_team);
    checks.check("array-index-preserved", i == 73);

    bool independent = false;
    bool released = false;
    if (all_initialized) {
        omp_set_lock(&locks[0]);
        bool acquired[4] = {true, false, false, false};
        for (int j = 1; j < 4; ++j)
            acquired[j] = omp_test_lock(&locks[j]) != 0;
        independent = acquired[1] && acquired[2] && acquired[3];
        for (int j = 3; j >= 0; --j) {
            if (acquired[j])
                omp_unset_lock(&locks[j]);
        }

        released = true;
        for (int j = 0; j < 4; ++j) {
            bool reacquired = omp_test_lock(&locks[j]) != 0;
            released = released && reacquired;
            if (reacquired)
                omp_unset_lock(&locks[j]);
        }
    }
    checks.check("array-locks-independent", independent);
    checks.check("array-locks-released", released);
    for (int j = 0; j < 4; ++j) {
        if (initialized[j] == 1)
            omp_destroy_lock(&locks[j]);
    }
    delete[] locks;
    checks.report();
    return checks.passed() ? 0 : 1;
}
