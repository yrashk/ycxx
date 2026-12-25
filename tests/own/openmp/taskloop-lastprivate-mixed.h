#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int input = 11;
    int reversed = 31;
    int start[4]{};
    int second_start[3]{};
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskloop num_tasks(4) firstprivate(input) lastprivate(input)
        for (int i = 0; i < 4; ++i) {
            start[i] = input;
            input += i + 1;
        }
#pragma omp taskloop num_tasks(3) lastprivate(reversed) firstprivate(reversed)
        for (int i = 0; i < 3; ++i) {
            second_start[i] = reversed;
            reversed += 2 * i + 1;
        }
    }
    checks.check("taskloop-mixed-firstprivate", start[0] == 11 && start[1] == 11 && start[2] == 11 &&
                 start[3] == 11 && second_start[0] == 31 && second_start[1] == 31 && second_start[2] == 31);
    checks.check("taskloop-mixed-lastprivate", input == (YCXX_TASKLOOP_MIXED_COPY ? 15 : 11));
    checks.check("taskloop-mixed-reversed-clauses", reversed == (YCXX_TASKLOOP_MIXED_COPY ? 36 : 31));
    checks.report();
    return checks.passed() ? 0 : 1;
}
