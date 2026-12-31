extern "C" {
#include "api.h"
}

static Tile tile{37, {}, 41};
static unsigned char expected[3][5];

static bool intact() {
    if (tile.prefix != 37 || tile.suffix != 41) return false;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 5; ++col)
            if (tile.cells[row][col] != expected[row][col]) return false;
    return true;
}

int main() {
    place(&tile, 2, 4);
    expected[2][4] = 4;
    if (!intact()) return 1;
    if (replace(&tile, 2, 3, -1) != 14) return 2;
    expected[1][3] = static_cast<unsigned char>(-1);
    if (!intact()) return 3;
    if (add(&tile, 1, 4, 9) != 23) return 4;
    expected[1][3] = 8;
    if (!intact()) return 5;
    if (add(&tile, 0, 1, -5) != 10) return 6;
    expected[0][0] = static_cast<unsigned char>(-5);
    return !intact();
}
