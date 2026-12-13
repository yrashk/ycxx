// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: task-depend-flow task-depend-anti task-depend-output task-depend-inout-publication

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
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int key = 0;
    int first_write = 0;
    int first_read = 0;
    int second_write = 0;
    int read_modify_write = 0;
    int flow = 0;
    int anti = 0;
    int output = 0;
    int last_read = 0;
#pragma omp parallel
#pragma omp single
    {
#pragma omp task depend(out: key) shared(first_write)
        publish(first_write, 17);
#pragma omp task depend(in: key) shared(first_write, first_read, flow)
        {
            flow = observe(first_write);
            publish(first_read, 23);
        }
#pragma omp task depend(out: key) shared(first_read, second_write, anti)
        {
            anti = observe(first_read);
            publish(second_write, 31);
        }
#pragma omp task depend(inout: key) shared(second_write, read_modify_write, output)
        {
            output = observe(second_write);
            publish(read_modify_write, 47);
        }
#pragma omp task depend(in: key) shared(read_modify_write, last_read)
        last_read = observe(read_modify_write);
    }

    checks.check("task-depend-flow", flow == 17);
    checks.check("task-depend-anti", anti == 23);
    checks.check("task-depend-output", output == 31);
    checks.check("task-depend-inout-publication", last_read == 47);
    checks.report();
    return checks.passed() ? 0 : 1;
}
