// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: task-final-included-false-clause task-final-included-if-false task-final-included-order

#include <omp.h>
#include "../coverage-checks.h"

void publish(int& marker, int value) noexcept {
#pragma omp atomic write relaxed
    marker = value;
}

int observe(int& marker) noexcept {
    int value = 0;
#pragma omp atomic read relaxed
    value = marker;
    return value;
}

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int sequence = 0;
    bool first_included = false;
    bool second_included = false;
    bool sequential = false;
#pragma omp parallel
#pragma omp single
    {
#pragma omp task final(1) shared(sequence, first_included, second_included, sequential)
        {
            int parent_rank = omp_get_thread_num();
            bool parent_final = omp_in_final() != 0;
#pragma omp task final(false) if(true) shared(sequence)
            {
                if (omp_in_final() && omp_get_thread_num() == parent_rank)
                    publish(sequence, 12);
            }
            first_included = parent_final && observe(sequence) == 12;

#pragma omp task if(false) shared(sequence)
            {
                int child_rank = omp_get_thread_num();
                if (omp_in_final() && child_rank == parent_rank && observe(sequence) == 12)
                    publish(sequence, 23);
#pragma omp task shared(sequence)
                {
                    if (omp_in_final() && omp_get_thread_num() == child_rank && observe(sequence) == 23)
                        publish(sequence, 34);
                }
                if (observe(sequence) == 34)
                    publish(sequence, 45);
            }
            second_included = observe(sequence) == 45;
            sequential = omp_in_final() && omp_get_thread_num() == parent_rank && second_included;
        }
    }

    checks.check("task-final-included-false-clause", first_included);
    checks.check("task-final-included-if-false", second_included);
    checks.check("task-final-included-order", sequential && observe(sequence) == 45);
    checks.report();
    return checks.passed() ? 0 : 1;
}
