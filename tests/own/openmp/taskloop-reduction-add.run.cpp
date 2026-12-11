// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskloop-reduction-initial-thread taskloop-reduction-empty taskloop-reduction-private-identity taskloop-reduction-conditioned-on-original taskloop-reduction-original-sum taskloop-reduction-before-team-join

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int initial_thread = 23;
    int empty = -17;
    int identity = -1;
    int identity_total = 0;
#pragma omp taskloop num_tasks(3) reduction(+: initial_thread)
    for (int i = -7; i < 3; ++i) {
        initial_thread += i;
    }
#pragma omp taskloop reduction(+: empty)
    for (int i = 4; i < 3; ++i) {
        empty += i;
    }
#pragma omp taskloop num_tasks(1) reduction(+: identity_total) shared(identity)
    for (int i = 0; i < 1; ++i) {
        identity = identity_total;
        identity_total += 4;
    }

    int original = 13;
    int before_join = 0;
    bool final_seen[7]{};
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskloop num_tasks(7) final(original == 13) reduction(+: original)
        for (int i = 0; i < 7; ++i) {
            final_seen[i] = omp_in_final() != 0;
            original += 2 * i;
        }
        before_join = original;
    }

    bool all_final = true;
    for (int i = 0; i < 7; ++i) {
        all_final = all_final && final_seen[i];
    }
    checks.check("taskloop-reduction-initial-thread", initial_thread == -2);
    checks.check("taskloop-reduction-empty", empty == -17);
    checks.check("taskloop-reduction-private-identity", identity == 0 && identity_total == 4);
    checks.check("taskloop-reduction-conditioned-on-original", all_final);
    checks.check("taskloop-reduction-original-sum", original == 55);
    checks.check("taskloop-reduction-before-team-join", before_join == 55);
    checks.report();
    return checks.passed() ? 0 : 1;
}
