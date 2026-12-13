// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskloop-if-undeferred taskloop-if-explicit-task taskloop-if-true-visits taskloop-final-state taskloop-final-included taskloop-final-false

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int marker = 19;
    int reference = 17;
    bool undeferred_thread[8]{};
    bool explicit_task[8]{};
    int true_visits[8]{};
    bool final_task[8]{};
    bool included_task[8]{};
    bool nonfinal_task[8]{};

#pragma omp parallel
#pragma omp single
    {
        const int encountering = omp_get_thread_num();
#pragma omp taskloop if(taskloop: marker == reference) num_tasks(3)
        for (int i = 0; i < 8; ++i) {
            undeferred_thread[i] = omp_get_thread_num() == encountering;
            explicit_task[i] = omp_in_explicit_task() != 0;
        }
#pragma omp taskloop if(marker != reference) num_tasks(4)
        for (int i = 0; i < 8; ++i) {
            ++true_visits[i];
        }
#pragma omp taskloop if(false) final(marker == 19) num_tasks(4)
        for (int i = 0; i < 8; ++i) {
            final_task[i] = omp_in_final() != 0;
            int child_result = 0;
#pragma omp task shared(child_result)
            {
                const int result = omp_in_final() && omp_get_thread_num() == encountering ? 1 : -1;
#pragma omp atomic write relaxed
                child_result = result;
            }
            int result = 0;
#pragma omp atomic read relaxed
            result = child_result;
            included_task[i] = result == 1;
#pragma omp taskwait
        }
#pragma omp taskloop final(reference == marker) num_tasks(3)
        for (int i = 0; i < 8; ++i) {
            nonfinal_task[i] = omp_in_final() == 0;
        }
    }

    bool right_thread = true;
    bool all_explicit = true;
    bool exactly_once = true;
    bool all_final = true;
    bool all_included = true;
    bool all_nonfinal = true;
    for (int i = 0; i < 8; ++i) {
        right_thread = right_thread && undeferred_thread[i];
        all_explicit = all_explicit && explicit_task[i];
        exactly_once = exactly_once && true_visits[i] == 1;
        all_final = all_final && final_task[i];
        all_included = all_included && included_task[i];
        all_nonfinal = all_nonfinal && nonfinal_task[i];
    }
    checks.check("taskloop-if-undeferred", right_thread);
    checks.check("taskloop-if-explicit-task", all_explicit);
    checks.check("taskloop-if-true-visits", exactly_once);
    checks.check("taskloop-final-state", all_final);
    checks.check("taskloop-final-included", all_included);
    checks.check("taskloop-final-false", all_nonfinal);
    checks.report();
    return checks.passed() ? 0 : 1;
}
