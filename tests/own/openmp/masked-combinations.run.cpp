// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: parallel-masked-team masked-taskloop-selected-rank parallel-masked-taskloop-completion

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    int team_size = 0;
    int primary = -1;
#pragma omp parallel masked num_threads(2) filter(0)
    {
        team_size = omp_get_num_threads();
        primary = omp_get_thread_num();
    }
    checks.check("parallel-masked-team", team_size >= 1 && team_size <= 2 && primary == 0);

    int selected[6]{};
    int masked_team = 0;
#pragma omp parallel num_threads(2)
    {
#pragma omp masked
        masked_team = omp_get_num_threads();
#pragma omp masked taskloop filter(0) grainsize(2) if(taskloop: 0)
        for (int i = 0; i < 6; ++i) selected[i] = omp_get_thread_num() + 1;
    }
    bool correct_rank = true;
    for (int i = 0; i < 6; ++i) {
        correct_rank = correct_rank && selected[i] == 1;
    }
    checks.check("masked-taskloop-selected-rank", correct_rank && masked_team >= 1 && masked_team <= 2);

    int visits[6]{};
    int snapshot = 7;
    int last = -1;
#pragma omp parallel masked taskloop num_threads(2) filter(0) num_tasks(strict: 2) firstprivate(snapshot) lastprivate(last) shared(visits)
    for (int i = 0; i < 6; ++i) {
        visits[i] = ++snapshot;
        last = 10 + i;
    }
    bool done = last == 15 && snapshot == 7;
    for (int i = 0; i < 6; ++i) done = done && visits[i] == 8 + i % 3;
    checks.check("parallel-masked-taskloop-completion", done);
    checks.report();
    return checks.passed() ? 0 : 1;
}
