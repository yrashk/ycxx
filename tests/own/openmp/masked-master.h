#include <omp.h>
#include "../coverage-checks.h"

inline int check_master() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    int rank = -1;
#pragma omp parallel master num_threads(2)
    rank = omp_get_thread_num();
    checks.check("parallel-master-primary", rank == 0);

    int separate[6]{};
#pragma omp parallel num_threads(2)
    {
#pragma omp master taskloop num_tasks(2)
        for (int i = 0; i < 6; ++i) separate[i] = 2 * i;
    }
    bool separate_ok = true;
    for (int i = 0; i < 6; ++i) separate_ok = separate_ok && separate[i] == 2 * i;
    checks.check("master-taskloop-completion", separate_ok);

    int combined[6]{};
#pragma omp parallel master taskloop num_threads(2) num_tasks(2) shared(combined)
    for (int i = 0; i < 6; ++i) combined[i] = 3 * i;
    bool combined_ok = true;
    for (int i = 0; i < 6; ++i) combined_ok = combined_ok && combined[i] == 3 * i;
    checks.check("parallel-master-taskloop-completion", combined_ok);
    checks.report();
    return checks.passed() ? 0 : 1;
}
