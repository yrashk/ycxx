// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskgroup-adjacent-single-team taskgroup-parents-at-exit taskgroup-descendants-at-exit taskgroup-background-at-join

#include <omp.h>
#include "../coverage-checks.h"

bool all_results(const int* values, int first) noexcept {
    for (int id = 0; id < 4; ++id) {
        if (values[id] != first + id)
            return false;
    }
    return true;
}

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int parents[4]{};
    int children[4]{};
    int grandchildren[4]{};
    int background = 0;
    int selected_rank = -1;
    int selected_size = 0;
    bool parents_observed = false;
    bool descendants_observed = false;
#pragma omp parallel
#pragma omp single
    {
        selected_rank = omp_get_thread_num();
        selected_size = omp_get_num_threads();
#pragma omp task shared(background)
        {
            background = 71;
        }
#pragma omp taskgroup
        {
            for (int id = 0; id < 4; ++id) {
#pragma omp task shared(parents)
                {
                    parents[id] += 100 + id;
#pragma omp task shared(children)
                    {
                        children[id] += 200 + id;
#pragma omp task shared(grandchildren)
                        {
                            grandchildren[id] += 300 + id;
                        }
                    }
                }
            }
        }
        parents_observed = all_results(parents, 100);
        descendants_observed = all_results(children, 200) && all_results(grandchildren, 300);
    }

    checks.check("taskgroup-adjacent-single-team",
                 selected_size == team && selected_rank >= 0 && selected_rank < team);
    checks.check("taskgroup-parents-at-exit", parents_observed);
    checks.check("taskgroup-descendants-at-exit", descendants_observed);
    checks.check("taskgroup-background-at-join", background == 71);
    checks.report();
    return checks.passed() ? 0 : 1;
}
