// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: stacked-tile-order stacked-tile-partial-grid tile-positive-strides

#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    int observed[64]{};
    int position = 0;
#pragma omp tile sizes(2,2)
#pragma omp tile sizes(2,2)
    for (int row = 0; row < 8; ++row)
        for (int column = 0; column < 8; ++column)
            observed[position++] = 10 * row + column;
    bool ordered = position == 64;
    int at = 0;
    for (int big_row = 0; big_row < 8; big_row += 4)
        for (int big_col = 0; big_col < 8; big_col += 4)
            for (int row_start = big_row; row_start < big_row + 4; row_start += 2)
                for (int col_start = big_col; col_start < big_col + 4; col_start += 2)
                    for (int row = row_start; row < row_start + 2; ++row)
                        for (int column = col_start; column < col_start + 2; ++column)
                            ordered = ordered && observed[at++] == 10 * row + column;
    checks.check("stacked-tile-order", ordered);

    int visits[7][11]{};
#pragma omp tile sizes(2,3)
#pragma omp tile sizes(3,2)
    for (int row = 0; row < 7; ++row)
        for (int column = -4; column < 7; ++column)
            ++visits[row][column + 4];
    bool once = true;
    for (int row = 0; row < 7; ++row)
        for (int column = 0; column < 11; ++column)
            once = once && visits[row][column] == 1;
    checks.check("stacked-tile-partial-grid", once);

    int strided[4][3]{};
    int sum = 0;
#pragma omp tile sizes(3,2)
    for (int row = -4; row < 8; row += 3)
        for (int column = 10; column <= 20; column += 5) {
            ++strided[(row + 4) / 3][(column - 10) / 5];
            sum += row + column;
        }
    bool strides = sum == 186;
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 3; ++column)
            strides = strides && strided[row][column] == 1;
    checks.check("tile-positive-strides", strides);
    checks.report();
    return checks.passed() ? 0 : 1;
}
