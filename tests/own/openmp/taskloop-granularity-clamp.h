#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    int counter = 0;
    int grains[4]{};
    int counts[4]{};
#pragma omp taskloop grainsize(0) firstprivate(counter) shared(grains) //! warning
    for (int i = 0; i < 4; ++i) {
        grains[i] = ++counter;
    }
#pragma omp taskloop num_tasks(strict: -1) firstprivate(counter) shared(counts) //! warning
    for (int i = 0; i < 4; ++i) {
        counts[i] = ++counter;
    }
    checks.check("taskloop-gcc-clamp-grainsize", grains[0] == 1 && grains[1] == 1 && grains[2] == 1 && grains[3] == 1);
    checks.check("taskloop-gcc-clamp-num-tasks", counts[0] == 1 && counts[1] == 2 && counts[2] == 3 && counts[3] == 4);
    checks.report();
    return checks.passed() ? 0 : 1;
}
