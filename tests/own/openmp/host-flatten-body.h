#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    int flat[12]{};
    int cursor = 0;
#pragma omp flatten depth(2)
    for (int row = -1; row < 3; ++row)
        for (int column = 4; column < 7; ++column)
            flat[cursor++] = 10 * row + column;
    bool ordered = cursor == 12;
    for (int i = 0; i < 12; ++i) ordered = ordered && flat[i] == 10 * (i / 3 - 1) + i % 3 + 4;
    checks.check("flatten-order", ordered);

    int visits[3][5]{};
#pragma omp unroll partial(4)
#pragma omp flatten depth(2)
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 5; ++column) {
            if (column == 2) continue;
            ++visits[row][column];
        }
    bool clipped = true;
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 5; ++column)
            clipped = clipped && visits[row][column] == (column == 2 ? 0 : 1);
    checks.check("flatten-unroll-tail", clipped);

    int empty = 0;
#pragma omp flatten
    for (int row = 0; row < 4; ++row)
        for (int column = 5; column < 2; ++column) ++empty;
    checks.check("flatten-empty-axis", empty == 0);

    int strides[6]{};
    int count = 0;
#pragma omp flatten depth(2)
    for (int row = -2; row <= 4; row += 3)
        for (int column = 5; column < 10; column += 4)
            strides[count++] = 10 * row + column;
    const int expected[6] = {-15, -11, 15, 19, 45, 49};
    bool seen = count == 6;
    for (int i = 0; i < 6; ++i) seen = seen && strides[i] == expected[i];
    checks.check("flatten-strided-axes", seen);
    checks.report();
    return checks.passed() ? 0 : 1;
}
