// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: parallel-tile-cyclic-rows parallel-tile-default-visits worksharing-tile-completion worksharing-tile-empty-axis worksharing-stride-tails worksharing-stride-lastprivate

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<6> checks;
    int ranks[11][5]{};
    int actual_threads = 0;
    int rows = 11;
#pragma omp parallel for num_threads(4) schedule(static,2) shared(ranks,actual_threads,rows)
#pragma omp tile sizes(2,3)
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < 5; ++column) {
            ranks[row][column] = omp_get_thread_num() + 1;
            if (row == 0 && column == 0) actual_threads = omp_get_num_threads();
        }
    bool cyclic = actual_threads > 0;
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < 5; ++column)
            cyclic = cyclic && ranks[row][column] == (row / 4) % actual_threads + 1;
    checks.check("parallel-tile-cyclic-rows", cyclic);

    int visits[5][3]{};
#pragma omp parallel for num_threads(4)
#pragma omp tile sizes(3,2)
    for (int row = -2; row <= 2; ++row)
        for (int column = 3; column < 6; ++column)
            ++visits[row + 2][column - 3];
    bool once = true;
    for (int row = 0; row < 5; ++row)
        for (int column = 0; column < 3; ++column) once = once && visits[row][column] == 1;
    checks.check("parallel-tile-default-visits", once);

    int values[7][5]{};
    int sum = 0;
    int columns = 5;
#pragma omp parallel num_threads(4)
    {
#pragma omp for schedule(static)
#pragma omp tile sizes(2,4)
        for (int row = 0; row < 7; ++row)
            for (int column = 0; column < columns; ++column)
                values[row][column] = 5 * row + column + 1;
        if (omp_get_thread_num() == 0)
            for (int row = 0; row < 7; ++row)
                for (int column = 0; column < columns; ++column) sum += values[row][column];
    }
    checks.check("worksharing-tile-completion", sum == 630);

    int empty[2]{};
#pragma omp parallel num_threads(4)
    {
#pragma omp for nowait
#pragma omp tile sizes(2,3)
        for (int row = 0; row < 0; ++row)
            for (int column = 0; column < 4; ++column) ++empty[0];
#pragma omp for
#pragma omp tile sizes(2,3)
        for (int row = 0; row < 3; ++row)
            for (int column = 2; column < 2; ++column) ++empty[1];
    }
    checks.check("worksharing-tile-empty-axis", empty[0] == 0 && empty[1] == 0);
    int strided_sum = 0;
#pragma omp parallel for schedule(static,2) reduction(+:strided_sum)
    for (int i = -5; i < 8; i += 3) strided_sum += i;
    checks.check("worksharing-stride-tails", strided_sum == 5);

    int last = 999;
    int strided_visits[4]{};
#pragma omp parallel num_threads(4)
    {
#pragma omp for schedule(static,2) lastprivate(last)
        for (last = -5; last <= 7; last += 4) ++strided_visits[(last + 5) / 4];
    }
    bool strided = last == 11;
    for (int visit : strided_visits) strided = strided && visit == 1;
    checks.check("worksharing-stride-lastprivate", strided);
    checks.report();
    return checks.passed() ? 0 : 1;
}
