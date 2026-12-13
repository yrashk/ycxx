// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskloop-initial-thread-num-tasks-cap taskloop-initial-thread-zero-trip taskloop-default-partition-visits

#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    int starts = 0;
    int per_task_count = 0;
    int visits[2]{};
#pragma omp taskloop num_tasks(8) firstprivate(per_task_count) shared(starts, visits)
    for (int index = -2; index < 0; ++index) {
        if (per_task_count == 0)
            ++starts;
        ++per_task_count;
        ++visits[index + 2];
    }
    checks.check("taskloop-initial-thread-num-tasks-cap",
                 starts == 2 && per_task_count == 0 && visits[0] == 1 && visits[1] == 1);

    int empty_end = -2;
    int zero_trip_effect = 0;
#pragma omp taskloop num_tasks(5) shared(zero_trip_effect)
    for (int index = -2; index < empty_end; ++index)
        zero_trip_effect += 3 + index;
    checks.check("taskloop-initial-thread-zero-trip", zero_trip_effect == 0);

    int default_visits[5]{};
#pragma omp taskloop shared(default_visits)
    for (int index = 2; index < 7; ++index)
        ++default_visits[index - 2];
    bool exactly_once = true;
    for (int slot = 0; slot < 5; ++slot)
        exactly_once = exactly_once && default_visits[slot] == 1;
    checks.check("taskloop-default-partition-visits", exactly_once);
    checks.report();
    return checks.passed() ? 0 : 1;
}
