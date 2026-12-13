// REQUIRES: linux-x86_64
// PARITY: #639
// CHECKS: large-array-zero large-array-access odd-byte-tail

#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    int zeroed[1024][512]{};
    int written[1024][512];
    const int end = 1023;
    const int column = 511;
    const int middle = 255;
    bool large_zero = zeroed[0][0] == 0 && zeroed[middle][column] == 0 && zeroed[end][column] == 0;
    for (int row = 0; row <= end; ++row) {
        written[row][column] = row - 17;
    }
    bool access = written[0][column] == -17 && written[middle][column] == 238 && written[end][column] == 1006;

    unsigned char tail[129]{};
    tail[0] = 7;
    tail[127] = 3;
    bool exact = tail[0] == 7 && tail[127] == 3 && tail[128] == 0;
    checks.check("large-array-zero", large_zero);
    checks.check("large-array-access", access);
    checks.check("odd-byte-tail", exact);
    checks.report();
    return checks.passed() ? 0 : 1;
}
