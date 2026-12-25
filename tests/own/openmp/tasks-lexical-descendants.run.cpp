// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: lexical-parents-at-barrier lexical-descendants-at-barrier lexical-descendant-snapshots

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int parent_effects[4]{};
    int child_effects[8]{};
    bool parents_complete = false;
    bool children_complete = false;
    bool child_snapshots = false;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank == 0) {
            for (int id = 0; id < 4; ++id) {
                int seed = 40 + 5 * id;
#pragma omp task shared(parent_effects)
                {
                    for (int child = 0; child < 2; ++child) {
                        int ticket = seed + 2 * child;
#pragma omp task shared(child_effects)
                        {
                            if (id >= 0 && id < 4 && child >= 0 && child < 2)
                                child_effects[2 * id + child] += ticket;
                        }
                        ticket = -1;
                    }
                    if (id >= 0 && id < 4)
                        parent_effects[id] += seed;
                }
                seed = -1;
            }
        }

#pragma omp barrier
        if (rank == omp_get_num_threads() - 1) {
            parents_complete = true;
            children_complete = true;
            child_snapshots = true;
            for (int id = 0; id < 4; ++id) {
                int expected = 40 + 5 * id;
                parents_complete = parents_complete && parent_effects[id] == expected;
                for (int child = 0; child < 2; ++child) {
                    int observed = child_effects[2 * id + child];
                    children_complete = children_complete && observed != 0;
                    child_snapshots = child_snapshots && observed == expected + 2 * child;
                }
            }
        }
    }

    checks.check("lexical-parents-at-barrier", parents_complete);
    checks.check("lexical-descendants-at-barrier", children_complete);
    checks.check("lexical-descendant-snapshots", child_snapshots);
    checks.report();
    return checks.passed() ? 0 : 1;
}
