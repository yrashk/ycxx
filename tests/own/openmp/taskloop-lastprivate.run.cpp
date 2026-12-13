// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskloop-lastprivate-iterations taskloop-lastprivate-int taskloop-lastprivate-double taskloop-lastprivate-pointer taskloop-lastprivate-before-team-join taskloop-lastprivate-zero-trips

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int scalar = 43;
    double fractional = -11.25;
    int values[8]{};
    int* pointer = values;
    int empty = 83;
    bool complete_before_join = false;

#pragma omp parallel
#pragma omp single
    {
#pragma omp taskloop num_tasks(3) lastprivate(scalar, fractional) lastprivate(pointer)
        for (int i = -2; i <= 5; ++i) {
            scalar = 20 + 3 * i;
            fractional = 0.5 + 0.25 * i;
            pointer = &values[i + 2];
            *pointer = scalar;
        }
        complete_before_join = scalar == 35 && fractional == 1.75 && pointer == &values[7];
#pragma omp taskloop lastprivate(empty)
        for (int i = 3; i < -2; ++i) {
            empty = i;
        }
    }

    bool all_iterations = true;
    for (int i = 0; i < 8; ++i) all_iterations = all_iterations && values[i] == 14 + 3 * i;
    checks.check("taskloop-lastprivate-iterations", all_iterations);
    checks.check("taskloop-lastprivate-int", scalar == 35);
    checks.check("taskloop-lastprivate-double", fractional == 1.75);
    checks.check("taskloop-lastprivate-pointer", pointer == &values[7]);
    checks.check("taskloop-lastprivate-before-team-join", complete_before_join);
    checks.check("taskloop-lastprivate-zero-trips", empty == 83);
    checks.report();
    return checks.passed() ? 0 : 1;
}
