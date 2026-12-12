// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskwait-depend-list-first taskwait-depend-list-second taskwait-depend-mixed-clauses

#include <omp.h>
#include "../coverage-checks.h"

void publish(int& flag, int value) noexcept {
#pragma omp atomic write relaxed
    flag = value;
}

int observe(int& flag) noexcept {
    int value = 0;
#pragma omp atomic read relaxed
    value = flag;
    return value;
}

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int left_read = 0;
    int right_write = 0;
    int observed_left = 0;
    int observed_right = 0;
    int mixed_left = 0;
    int mixed_right = 0;
    int observed_mixed_left = 0;
    int observed_mixed_right = 0;
#pragma omp parallel
#pragma omp single
    {
        int first = 0;
        int second = 0;
        int& second_alias = second;
#pragma omp task depend(in: first) shared(left_read)
        publish(left_read, 67);
#pragma omp task depend(inout: second) shared(right_write)
        publish(right_write, 71);
#pragma omp taskwait depend(inout: first, second_alias)
        observed_left = observe(left_read);
        observed_right = observe(right_write);

        int third = 0;
        int fourth = 0;
#pragma omp task depend(out: third) shared(mixed_left)
        publish(mixed_left, 79);
#pragma omp task depend(in: fourth) shared(mixed_right)
        publish(mixed_right, 83);
#pragma omp taskwait depend(in: third) depend(out: fourth)
        observed_mixed_left = observe(mixed_left);
        observed_mixed_right = observe(mixed_right);
    }
    checks.check("taskwait-depend-list-first", observed_left == 67);
    checks.check("taskwait-depend-list-second", observed_right == 71);
    checks.check("taskwait-depend-mixed-clauses", observed_mixed_left == 79 && observed_mixed_right == 83);
    checks.report();
    return checks.passed() ? 0 : 1;
}
