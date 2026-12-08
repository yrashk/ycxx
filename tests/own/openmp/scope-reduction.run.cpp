// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: scope-reference-identity scope-static-original scope-restored-storage scope-nowait-reduction

#include <omp.h>
#include "../coverage-checks.h"

void scope_trial(float& total, int* identities, int& seen, bool& restored) noexcept {
    static int count = 7;
    float* original_total = &total;
    int* original_count = &count;
    int rank = omp_get_thread_num();
#pragma omp scope reduction(+:total, count)
    {
        identities[rank] = total == 0.0f && count == 0 && &total != original_total && &count != original_count;
        total += 0.5f * (rank + 1);
        ++count;
    }
#pragma omp masked
    {
        seen = count;
        restored = &total == original_total && &count == original_count;
    }
}

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    int team = omp_get_thread_limit() >= 4 ? 4 : omp_get_thread_limit();
    omp_set_num_threads(team);
    float total = 3.0f;
    int identities[4]{};
    int seen = 0;
    bool restored = false;
    int bonus = 11;
#pragma omp parallel shared(total, identities, seen, restored, bonus)
    {
        scope_trial(total, identities, seen, restored);
#pragma omp scope nowait reduction(+:bonus)
        { bonus += 2; }
    }
    bool initialized = true;
    for (int i = 0; i < team; ++i) initialized = initialized && identities[i] == 1;
    checks.check("scope-reference-identity", initialized && total == 3.0f + 0.25f * team * (team + 1));
    checks.check("scope-static-original", seen == 7 + team);
    checks.check("scope-restored-storage", restored);
    checks.check("scope-nowait-reduction", bonus == 11 + 2 * team);
    checks.report();
    return checks.passed() ? 0 : 1;
}
