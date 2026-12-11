// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: task-if-depend-older-writer task-if-depend-complete-at-resume task-if-depend-older-reader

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

    int write_key = 0;
    int read_key = 0;
    int value = 0;
    int reader_finished = 0;
    int saw_writer = 0;
    int saw_reader = 0;
    int after_false_writer = 0;
#pragma omp parallel
#pragma omp single
    {
#pragma omp task depend(out: write_key) shared(value)
        publish(value, 43);
#pragma omp task if(task: 0) depend(inout: write_key) shared(value, saw_writer)
        {
            saw_writer = observe(value);
            publish(value, 59);
        }
        after_false_writer = observe(value);

#pragma omp task depend(in: read_key) shared(reader_finished)
        publish(reader_finished, 61);
#pragma omp task depend(out: read_key) if(false) shared(reader_finished, saw_reader)
        saw_reader = observe(reader_finished);
    }

    checks.check("task-if-depend-older-writer", saw_writer == 43);
    checks.check("task-if-depend-complete-at-resume", after_false_writer == 59);
    checks.check("task-if-depend-older-reader", saw_reader == 61);
    checks.report();
    return checks.passed() ? 0 : 1;
}
