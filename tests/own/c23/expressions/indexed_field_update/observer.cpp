extern "C" {
#include "api.h"
}

int main() {
    constexpr unsigned char maximum = static_cast<unsigned char>(-1);
    Board b{7, {11, 13, -17, 19}, {{23, 29, 31}, {37, 41, maximum}}, 43};
    if (advance(&b, 2) != -17 || b.lane[2] != -16) return 1;
    if (retreat(&b, 3) != 18 || b.lane[3] != 18) return 2;
    if (raise_cell(&b, 1, 2) != 0 || b.grid[1][2] != 0) return 3;
    if (lower_cell(&b, 1, 2) != 0 || b.grid[1][2] != maximum) return 4;
    if (step(&b, 0, 1) != 13 || b.lane[1] != 14 || b.grid[0][2] != 30) return 5;
    if (b.lane[0] != 11 || b.grid[0][0] != 23 || b.grid[0][1] != 29) return 6;
    return b.guard != 7 || b.tail != 43 || b.grid[1][0] != 37 || b.grid[1][1] != 41;
}
