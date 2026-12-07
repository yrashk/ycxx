// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: firstprivate-int-copy firstprivate-float-copy firstprivate-double-copy firstprivate-distinct-storage firstprivate-task-local-writes firstprivate-mixed-data-sharing firstprivate-original-aliases

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int amount = 5;
    amount += 12;
    float fraction = 1.5f;
    fraction += 0.25f;
    double offset = -2.0;
    offset -= 0.125;
    int temporary = -20;
    int shared_value = 23;
    int* original_amount = &amount;
    float* original_fraction = &fraction;
    double* original_offset = &offset;
    int* original_shared = &shared_value;

    int* amounts[2]{};
    float* fractions[2]{};
    double* offsets[2]{};
    bool initial_amount[2]{};
    bool initial_fraction[2]{};
    bool initial_offset[2]{};
    bool distinct[2]{};
    bool local_writes[2]{};
    bool mixed_sharing[2]{};
    bool aliases_preserved[2]{};

#pragma omp parallel shared(shared_value) firstprivate(amount, fraction) private(temporary) firstprivate(offset)
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 2) {
            amounts[rank] = &amount;
            fractions[rank] = &fraction;
            offsets[rank] = &offset;
        }
#pragma omp barrier
        if (rank >= 0 && rank < 2) {
            initial_amount[rank] = amount == 17;
            initial_fraction[rank] = fraction == 1.75f;
            initial_offset[rank] = offset == -2.125;
            bool separate = &amount != original_amount && &fraction != original_fraction &&
                            &offset != original_offset;
            if (team == 2) {
                int peer = 1 - rank;
                separate = separate && &amount != amounts[peer] && &fraction != fractions[peer] &&
                           &offset != offsets[peer];
            }
            distinct[rank] = separate;
            // Compare the live addresses before writing to any of the firstprivate copies.
            if (separate) {
                amount += rank + 1;
                fraction += rank == 0 ? 0.25f : 0.5f;
                offset -= rank == 0 ? 0.125 : 0.25;
            }
            temporary = rank + 70;
            if (rank == 0)
                shared_value += 4;
        }
#pragma omp barrier
        if (rank >= 0 && rank < 2) {
            local_writes[rank] = amount == 18 + rank &&
                                 fraction == (rank == 0 ? 2.0f : 2.25f) &&
                                 offset == (rank == 0 ? -2.25 : -2.375);
            mixed_sharing[rank] = temporary == rank + 70 &&
                                  &shared_value == original_shared && shared_value == 27;
            aliases_preserved[rank] = *original_amount == 17 && *original_fraction == 1.75f &&
                                      *original_offset == -2.125;
        }
    }

    int last = team - 1;
    checks.check("firstprivate-int-copy", initial_amount[0] && initial_amount[last]);
    checks.check("firstprivate-float-copy", initial_fraction[0] && initial_fraction[last]);
    checks.check("firstprivate-double-copy", initial_offset[0] && initial_offset[last]);
    checks.check("firstprivate-distinct-storage", distinct[0] && distinct[last]);
    checks.check("firstprivate-task-local-writes", local_writes[0] && local_writes[last]);
    checks.check("firstprivate-mixed-data-sharing", mixed_sharing[0] && mixed_sharing[last] &&
                 shared_value == 27 && temporary == -20);
    checks.check("firstprivate-original-aliases", aliases_preserved[0] && aliases_preserved[last] &&
                 amount == 17 && fraction == 1.75f && offset == -2.125);
    checks.report();
    return checks.passed() ? 0 : 1;
}
