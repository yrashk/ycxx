#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int index = 99;
    int last = 97;
    int empty = 95;
    int after_group = 0;
    int nested[7]{};
    int visits[6]{};
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskloop num_tasks(3) private(index)
        for (index = 0; index < 7; ++index) {
#pragma omp task
            {
                nested[index] = index + 11;
            }
        }
#pragma omp taskloop lastprivate(last) num_tasks(4)
        for (last = -2; last <= 3; ++last) {
            visits[last + 2] = last + 17;
        }
        after_group = last;
#pragma omp taskloop lastprivate(empty)
        for (empty = 7; empty < 3; ++empty) {
            (void)empty;
        }
    }

    bool captured = true;
    bool visited = true;
    for (int i = 0; i < 7; ++i) captured = captured && nested[i] == i + 11;
    for (int i = 0; i < 6; ++i) visited = visited && visits[i] == i + 15;
    checks.check("taskloop-index-original", index == 99);
    checks.check("taskloop-index-nested-task", captured);
    checks.check("taskloop-index-visits", visited);
    checks.check("taskloop-index-lastprivate", last == 4 && after_group == 4);
    checks.check("taskloop-index-lastprivate-empty", empty == YCXX_TASKLOOP_EMPTY_INDEX);
    checks.report();
    return checks.passed() ? 0 : 1;
}
