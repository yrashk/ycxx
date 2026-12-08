#include <omp.h>
#include "../coverage-checks.h"

inline int check_filter(bool ignore_taskloop_filter) {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    int team = 0;
    int simple = -1;
    int separate = -1;
    int combined = -1;
#pragma omp parallel num_threads(2)
    {
#pragma omp masked
        team = omp_get_num_threads();
#pragma omp masked taskloop filter(1) shared(separate) num_tasks(1) if(taskloop: 0)
        for (int i = 0; i < 1; ++i) separate = omp_get_thread_num();
    }
#pragma omp parallel masked num_threads(2) filter(1)
    simple = omp_get_thread_num();
#pragma omp parallel masked taskloop num_threads(2) filter(1) shared(combined) num_tasks(1) if(taskloop: 0)
    for (int i = 0; i < 1; ++i) combined = omp_get_thread_num();

    const int expected_filtered = team == 2 ? 1 : -1;
    const int expected_taskloop = ignore_taskloop_filter ? 0 : expected_filtered;
    checks.check("parallel-masked-filter", simple == expected_filtered);
    checks.check("masked-taskloop-filter-mode", separate == expected_taskloop);
    checks.check("parallel-masked-taskloop-filter-mode", combined == expected_taskloop);
    checks.report();
    return checks.passed() ? 0 : 1;
}
