// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: extrema-team-size default-if-min relaxed-if-max acquire-if-min release-if-max acq-rel-ternary-min seq-cst-ternary-max extrema-false-branches

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<8> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    int team = limit < 4 ? limit : 4;
    omp_set_num_threads(team);

    int candidates[12]{-18, -5, -33, 17, 4, -51, 8, -2, 23, -71, 52, -13};
    int min_default = 9;
    int max_relaxed = -24;
    int min_acquire = 16;
    int max_release = -91;
    int min_acq_rel = 8;
    int max_seq_cst = -35;
    int team_sizes[4]{};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        int workers = omp_get_num_threads();
        if (rank >= 0 && rank < 4)
            team_sizes[rank] = workers;

        for (int repeat = 0; repeat < 32; ++repeat) {
            for (int index = rank; index < 12; index += workers) {
                int candidate = candidates[index];
#pragma omp atomic compare
                if (candidate < min_default) {
                    min_default = candidate;
                }
#pragma omp atomic compare relaxed
                if (max_relaxed < candidate) {
                    max_relaxed = candidate;
                }
#pragma omp atomic acquire compare
                if (min_acquire > candidate) {
                    min_acquire = candidate;
                }
#pragma omp atomic compare release
                if (candidate > max_release) {
                    max_release = candidate;
                }
#pragma omp atomic compare acq_rel
                min_acq_rel = min_acq_rel > candidate ? candidate : min_acq_rel;
#pragma omp atomic compare seq_cst
                max_seq_cst = candidate > max_seq_cst ? candidate : max_seq_cst;
            }
        }
    }

    int stable_min = -55;
    int stable_max = 27;
    int middle = -2;
#pragma omp atomic compare
    if (middle < stable_min) {
        stable_min = middle;
    }
#pragma omp atomic compare seq_cst
    stable_max = stable_max < middle ? middle : stable_max;

    bool right_team = true;
    for (int rank = 0; rank < team; ++rank)
        right_team = right_team && team_sizes[rank] == team;
    checks.check("extrema-team-size", right_team);
    checks.check("default-if-min", min_default == -71);
    checks.check("relaxed-if-max", max_relaxed == 52);
    checks.check("acquire-if-min", min_acquire == -71);
    checks.check("release-if-max", max_release == 52);
    checks.check("acq-rel-ternary-min", min_acq_rel == -71);
    checks.check("seq-cst-ternary-max", max_seq_cst == 52);
    checks.check("extrema-false-branches", stable_min == -55 && stable_max == 27);
    checks.report();
    return checks.passed() ? 0 : 1;
}
