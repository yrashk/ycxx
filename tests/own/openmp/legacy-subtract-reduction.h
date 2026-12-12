#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    int team = limit < 3 ? limit : 3;
    omp_set_num_threads(team);

    int combined = 37;
#pragma omp parallel for schedule(static, 2) reduction(-:combined)
    for (int index = -2; index <= 4; ++index)
        combined -= 2 * index + 7;

    int empty_bound = 0;
    int empty_combined = 19;
#pragma omp parallel for reduction(-:empty_combined)
    for (int index = 0; index < empty_bound; ++index)
        empty_combined -= index + 3;

    int standalone = -11;
    int private_start = 99;
    int generic = 21;
    int terms[6]{-4, 7, -6, 2, 1, 9};
    int empty_standalone = -17;
    int empty_generic = 23;
    bool visible[3]{};
#pragma omp parallel
    {
#pragma omp for schedule(static, 1) reduction(-:standalone)
        for (int index = 3; index < 4; ++index) {
            private_start = standalone;
            standalone += 4 * index;
        }
        bool complete = standalone == 1;

#pragma omp loop bind(parallel) reduction(-:generic)
        for (int index = 0; index < 6; ++index)
            generic -= terms[index];
        complete = (generic == 12) && complete;

#pragma omp for schedule(static) reduction(-:empty_standalone)
        for (int index = 0; index < empty_bound; ++index)
            empty_standalone -= index + 3;
        complete = (empty_standalone == -17) && complete;

#pragma omp loop bind(parallel) reduction(-:empty_generic)
        for (int index = 0; index < empty_bound; ++index)
            empty_generic -= index + 3;
        complete = (empty_generic == 23) && complete;

        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 3)
            visible[rank] = complete && omp_get_num_threads() == team;
    }

    bool all_visible = true;
    for (int rank = 0; rank < team; ++rank)
        all_visible = all_visible && visible[rank];
    checks.check("subtract-combined-adds-negative-partials", combined == -26);
    checks.check("subtract-standalone-zero-private-identity", private_start == 0);
    checks.check("subtract-standalone-adds-positive-partial", standalone == 1);
    checks.check("subtract-generic-adds-mixed-partials", generic == 12);
    checks.check("subtract-empty-preserves-originals",
                 empty_combined == 19 && empty_standalone == -17 && empty_generic == 23);
    checks.check("subtract-results-visible-before-resume", all_visible);
    checks.report();
    return checks.passed() ? 0 : 1;
}
