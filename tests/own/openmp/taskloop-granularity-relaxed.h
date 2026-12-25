#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    int counter = 0;
    int grains[5]{};
    int counts[5]{};
#pragma omp taskloop grainsize(relaxed: 2) firstprivate(counter) shared(grains) //! error
    for (int i = 0; i < 5; ++i) {
        grains[i] = ++counter;
    }
#pragma omp taskloop num_tasks(relaxed: 2) firstprivate(counter) shared(counts) //! error
    for (int i = 0; i < 5; ++i) {
        counts[i] = ++counter;
    }
    checks.check("taskloop-explicit-relaxed-grain", grains[0] == 1 && grains[1] == 2 && grains[2] == 1 &&
                 grains[3] == 2 && grains[4] == 1);
    checks.check("taskloop-explicit-relaxed-count", counts[0] == 1 && counts[1] == 2 && counts[2] == 3 &&
                 counts[3] == 1 && counts[4] == 2);
    checks.report();
    return checks.passed() ? 0 : 1;
}
