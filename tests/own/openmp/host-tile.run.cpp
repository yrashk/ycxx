// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: tile-complete-order tile-partial-visits tile-partial-starts tile-empty-axes

#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    int trace[16]{};
    int cursor = 0;
#pragma omp tile sizes(2,2)
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 4; ++column)
            trace[cursor++] = 10 * row + column;
    const int expected[16] = {0, 1, 10, 11, 2, 3, 12, 13, 20, 21, 30, 31, 22, 23, 32, 33};
    bool ordered = cursor == 16;
    for (int i = 0; i < 16; ++i) ordered = ordered && trace[i] == expected[i];
    checks.check("tile-complete-order", ordered);

    int visited[5][3]{};
    int checksum = 0;
#pragma omp tile sizes(2,2)
    for (int row = -2; row <= 2; ++row) {
        for (int column = 3; column < 6; ++column) {
            ++visited[row + 2][column - 3];
            checksum += 3 * row + column;
        }
    }
    bool once = true;
    for (int row = 0; row < 5; ++row)
        for (int column = 0; column < 3; ++column) once = once && visited[row][column] == 1;
    checks.check("tile-partial-visits", once);
    checks.check("tile-partial-starts", checksum == 60);

    int empty = 0;
#pragma omp tile sizes(2,3)
    for (int row = 3; row < 0; ++row)
        for (int column = 0; column < 4; ++column) ++empty;
#pragma omp tile sizes(2,3)
    for (int row = 0; row < 4; ++row)
        for (int column = 3; column < 0; ++column) ++empty;
    checks.check("tile-empty-axes", empty == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
