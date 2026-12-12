// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: task-if-false-body-before-resume task-if-qualified-false-before-resume task-if-zero-parent-before-resume task-if-nested-false-before-resume task-if-true-tasks-at-group-exit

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
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int false_body = 0;
    int qualified_false = 0;
    int zero_parent = 0;
    int nested_false = 0;
    int nested_true = 0;
    int nested_one = 0;
    int direct_one = 0;
    int after_false = 0;
    int after_qualified_false = 0;
    int after_zero_parent = 0;
    int after_nested_false = 0;
    bool true_tasks_complete = false;
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskgroup
        {
#pragma omp task if(false) shared(false_body)
            publish(false_body, 11);
            after_false = observe(false_body);

#pragma omp task if(task: false) shared(qualified_false)
            publish(qualified_false, 17);
            after_qualified_false = observe(qualified_false);

#pragma omp task if(0) shared(zero_parent, after_nested_false)
            {
#pragma omp task if(task: 0) shared(nested_false)
                publish(nested_false, 23);
                after_nested_false = observe(nested_false);
#pragma omp task if(true) shared(nested_true)
                publish(nested_true, 29);
#pragma omp task if(task: 1) shared(nested_one)
                publish(nested_one, 31);
                publish(zero_parent, 37);
            }
            after_zero_parent = observe(zero_parent);
#pragma omp task if(1) shared(direct_one)
            publish(direct_one, 41);
        }
        true_tasks_complete = observe(nested_true) == 29 && observe(nested_one) == 31 &&
                              observe(direct_one) == 41;
    }

    checks.check("task-if-false-body-before-resume", after_false == 11);
    checks.check("task-if-qualified-false-before-resume", after_qualified_false == 17);
    checks.check("task-if-zero-parent-before-resume", after_zero_parent == 37);
    checks.check("task-if-nested-false-before-resume", after_nested_false == 23);
    checks.check("task-if-true-tasks-at-group-exit", true_tasks_complete);
    checks.report();
    return checks.passed() ? 0 : 1;
}
