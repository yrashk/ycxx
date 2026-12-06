// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: cyclic-chunk-ownership requested-team-size short-final-chunk private-reduction-across-chunks
// CHECKS: chunked-reduction-total more-workers-than-chunks idle-worker-reduction zero-trip-visits zero-trip-reduction

#include <omp.h>
#include "../coverage-checks.h"

int observe_chunks(int bound, int* owners, int* team_sizes, int* partial_before) {
    int total = 17;
#pragma omp parallel for schedule(static, 3) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        owners[i] = omp_get_thread_num() + 1;
        team_sizes[i] = omp_get_num_threads();
        partial_before[i] = total;
        total += i + 1;
    }
    return total;
}

int main() {
    ycxx_test::Checks<9> checks;
    omp_set_max_active_levels(1);

    omp_set_num_threads(2);
    int cyclic_owners[12] = {};
    int cyclic_teams[12] = {};
    int cyclic_partials[12] = {};
    int cyclic_total = observe_chunks(11, cyclic_owners, cyclic_teams, cyclic_partials);
    bool cyclic_matches = true;
    for (int i = 0; i < 9; ++i) {
        int rank = (i / 3) % 2;
        if (cyclic_owners[i] != rank + 1)
            cyclic_matches = false;
    }
    checks.check("cyclic-chunk-ownership", cyclic_matches);

    bool team_matches = true;
    bool partials_match = true;
    int expected_partials[2] = {};
    for (int i = 0; i < 11; ++i) {
        if (cyclic_teams[i] != 2)
            team_matches = false;
        int rank = (i / 3) % 2;
        if (cyclic_partials[i] != expected_partials[rank])
            partials_match = false;
        expected_partials[rank] += i + 1;
    }
    checks.check("requested-team-size", team_matches);
    checks.check("short-final-chunk", cyclic_owners[9] == 2 && cyclic_owners[10] == 2 &&
                                      cyclic_owners[11] == 0 && cyclic_teams[11] == 0 && cyclic_partials[11] == 0);
    checks.check("private-reduction-across-chunks", partials_match);
    checks.check("chunked-reduction-total", cyclic_total == 83);

    omp_set_num_threads(4);
    int sparse_owners[12] = {};
    int sparse_teams[12] = {};
    int sparse_partials[12] = {};
    int sparse_total = observe_chunks(5, sparse_owners, sparse_teams, sparse_partials);
    bool sparse_matches = true;
    for (int i = 0; i < 12; ++i) {
        int owner = i < 5 ? i / 3 + 1 : 0;
        int team = i < 5 ? 4 : 0;
        if (sparse_owners[i] != owner || sparse_teams[i] != team)
            sparse_matches = false;
    }
    checks.check("more-workers-than-chunks", sparse_matches);
    checks.check("idle-worker-reduction", sparse_total == 32);

    int zero_owners[12] = {};
    int zero_teams[12] = {};
    int zero_partials[12] = {};
    int zero_total = observe_chunks(0, zero_owners, zero_teams, zero_partials);
    bool untouched = true;
    for (int i = 0; i < 12; ++i) {
        if (zero_owners[i] != 0 || zero_teams[i] != 0 || zero_partials[i] != 0)
            untouched = false;
    }
    checks.check("zero-trip-visits", untouched);
    checks.check("zero-trip-reduction", zero_total == 17);

    checks.report();
    return checks.passed() ? 0 : 1;
}
