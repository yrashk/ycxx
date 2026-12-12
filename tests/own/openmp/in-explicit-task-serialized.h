#include <omp.h>
#include "../coverage-checks.h"

void read_serialized_queries(int* result) noexcept {
#pragma omp parallel num_threads(1)
    {
        result[0] = omp_in_explicit_task();
    }
    omp_set_num_threads(1);
#pragma omp parallel
    {
        result[1] = omp_in_explicit_task();
    }
    result[2] = omp_in_explicit_task();
}

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    const bool clang_mode = YCXX_EXPLICIT_TASK_CLANG_MODE;
    const bool one_worker = omp_get_thread_limit() == 1;
    int initial[3] = {-1, -1, -1};
    int inactive[3] = {-1, -1, -1};
    int capped_or_active[3] = {-1, -1, -1};
#pragma omp task if(0) shared(initial)
    { read_serialized_queries(initial); }
#pragma omp parallel num_threads(1)
#pragma omp single
    {
#pragma omp task if(0) shared(inactive)
        { read_serialized_queries(inactive); }
    }
#pragma omp parallel num_threads(2)
#pragma omp single
    {
#pragma omp task if(0) shared(capped_or_active)
        { read_serialized_queries(capped_or_active); }
    }

    checks.check("explicit-task-initial-nested", initial[0] == 0 && initial[1] == 0);
    checks.check("explicit-task-inactive-request", inactive[0] == int(clang_mode));
    checks.check("explicit-task-inactive-inherited", inactive[1] == int(clang_mode));
    const int expected = int(clang_mode && one_worker);
    checks.check("explicit-task-active-or-capped", capped_or_active[0] == expected && capped_or_active[1] == expected);
    checks.check("explicit-task-restore-after-team", initial[2] == 1 && inactive[2] == 1 &&
                 capped_or_active[2] == 1 && omp_in_explicit_task() == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
