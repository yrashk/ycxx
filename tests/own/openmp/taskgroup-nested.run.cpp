// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskgroup-inner-private-member-storage taskgroup-outer-after-inner-exit

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    bool inner_completed[3]{};
    int outside_inner[3]{};
    bool inner_observed = false;
    bool outer_observed = false;
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskgroup
        {
            for (int id = 0; id < 3; ++id) {
#pragma omp task shared(inner_completed)
                {
                    int members[2]{};
#pragma omp taskgroup
                    {
                        for (int member = 0; member < 2; ++member) {
#pragma omp task shared(members)
                            {
                                members[member] += 20 + 4 * id + member;
                            }
                        }
                    }
                    inner_completed[id] = members[0] == 20 + 4 * id &&
                                          members[1] == 21 + 4 * id;
#pragma omp task shared(outside_inner)
                    {
                        outside_inner[id] += 80 + id;
                    }
                }
            }
        }
        inner_observed = true;
        outer_observed = true;
        for (int id = 0; id < 3; ++id) {
            inner_observed = inner_observed && inner_completed[id];
            outer_observed = outer_observed && outside_inner[id] == 80 + id;
        }
    }

    checks.check("taskgroup-inner-private-member-storage", inner_observed);
    checks.check("taskgroup-outer-after-inner-exit", outer_observed);
    checks.report();
    return checks.passed() ? 0 : 1;
}
