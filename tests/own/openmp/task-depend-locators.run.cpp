// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: task-depend-reference-locator-input task-depend-reference-locator-output taskgroup-depend-older-sibling

#include <omp.h>
#include "../coverage-checks.h"

bool group_waits_on_older_sibling() noexcept {
    int key = 0;
    int older_effect = 0;
    int member_effect = 0;
    int observed_at_exit = 0;
#pragma omp parallel num_threads(1)
#pragma omp single
    {
        int& member_locator = key;
#pragma omp task depend(out: key) shared(older_effect)
        older_effect = 29;
#pragma omp taskgroup
        {
#pragma omp task depend(in: member_locator) shared(older_effect, member_effect)
            member_effect = older_effect + 7;
        }
        observed_at_exit = member_effect;
    }
    return observed_at_exit == 36;
}

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int storage = 0;
    int published = 0;
    int republished = 0;
    int through_reference = 0;
    int through_original = 0;
#pragma omp parallel
#pragma omp single
    {
        int& locator_only = storage;
#pragma omp task depend(out: storage) shared(published)
        {
#pragma omp atomic write relaxed
            published = 53;
        }
#pragma omp task depend(inout: locator_only) shared(published, republished, through_reference)
        {
#pragma omp atomic read relaxed
            through_reference = published;
#pragma omp atomic write relaxed
            republished = 61;
        }
#pragma omp task depend(in: storage) shared(republished, through_original)
        {
#pragma omp atomic read relaxed
            through_original = republished;
        }
    }
    checks.check("task-depend-reference-locator-input", through_reference == 53);
    checks.check("task-depend-reference-locator-output", through_original == 61);
    checks.check("taskgroup-depend-older-sibling", group_waits_on_older_sibling());
    checks.report();
    return checks.passed() ? 0 : 1;
}
