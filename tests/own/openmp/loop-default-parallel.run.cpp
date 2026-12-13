// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: loop-default-exactly-once loop-default-private-temporary loop-default-additive-reduction loop-default-induction-lastprivate loop-default-complete-before-resume

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int index = -77;
    int temporary = -31;
    int sum = 5;
    int visits[20]{};
    int values[20]{};
    bool completed[2]{};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
#pragma omp loop private(temporary) reduction(+:sum) lastprivate(index)
        for (index = 2; index <= 8; ++index) {
            temporary = 3 * index - 4;
            if (rank >= 0 && rank < 2) {
                int slot = 10 * rank + index;
                visits[slot] += 1;
                values[slot] = temporary;
            }
            sum += temporary;
        }
        bool finished = sum == 82 && index == 9;
        for (int i = 2; i <= 8; ++i)
            finished = finished && visits[i] + visits[10 + i] == 1;
        if (rank >= 0 && rank < 2)
            completed[rank] = finished && omp_get_num_threads() == team;
    }

    bool exactly_once = true;
    bool correct_values = temporary == -31;
    for (int i = 0; i < 10; ++i) {
        bool in_range = i >= 2 && i <= 8;
        exactly_once = exactly_once && visits[i] + visits[10 + i] == (in_range ? 1 : 0);
        correct_values = correct_values && values[i] + values[10 + i] == (in_range ? 3 * i - 4 : 0);
    }
    checks.check("loop-default-exactly-once", exactly_once);
    checks.check("loop-default-private-temporary", correct_values);
    checks.check("loop-default-additive-reduction", sum == 82);
    checks.check("loop-default-induction-lastprivate", index == 9);
    checks.check("loop-default-complete-before-resume", completed[0] && completed[team - 1]);
    checks.report();
    return checks.passed() ? 0 : 1;
}
