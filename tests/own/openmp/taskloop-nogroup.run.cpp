// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskloop-nogroup-captures taskloop-nogroup-group-descendants taskloop-nogroup-taskwait taskloop-nogroup-lastprivate

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int visits[12]{};
    int descendants[12]{};
    int waited[7]{};
    int snapshot = 11;
    int last = -1;
    bool captures_ok = true;
    bool group_ok = true;
    bool wait_ok = true;
    int last_after_wait = -1;
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskgroup
        {
#pragma omp taskloop nogroup grainsize(3) firstprivate(snapshot)
            for (int i = 0; i < 12; ++i) {
                visits[i] = snapshot + i;
#pragma omp task shared(descendants)
                descendants[i] = i + 1;
            }
            snapshot = 29;
        }
        for (int i = 0; i < 12; ++i) {
            captures_ok = captures_ok && visits[i] == 11 + i;
            group_ok = group_ok && descendants[i] == i + 1;
        }
#pragma omp taskloop nogroup num_tasks(2) lastprivate(last)
        for (int i = 0; i < 7; ++i) {
            last = 2 * i;
            waited[i] = i + 3;
        }
#pragma omp taskwait
        for (int i = 0; i < 7; ++i) {
            wait_ok = wait_ok && waited[i] == i + 3;
        }
        last_after_wait = last;
    }
    checks.check("taskloop-nogroup-captures", captures_ok && snapshot == 29);
    checks.check("taskloop-nogroup-group-descendants", group_ok);
    checks.check("taskloop-nogroup-taskwait", wait_ok);
    checks.check("taskloop-nogroup-lastprivate", last_after_wait == 12);
    checks.report();
    return checks.passed() ? 0 : 1;
}
