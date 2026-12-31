extern "C" {
#include "api.h"
}

static int pairs;
static int blocks;

extern "C" Pair point(int n) {
    ++pairs;
    return Pair{n + 5, 11 - n};
}

extern "C" Block series(int n) {
    ++blocks;
    return Block{{n, 7, -13, 19, -23, 31 - n}};
}

int main() {
    Pair small = forward_pair(point, -17);
    if (small.x != -12 || small.y != 28 || pairs != 1) return 1;
    Block large = forward_block(series, 41);
    if (large.lane[0] != 41 || large.lane[1] != 7 || large.lane[2] != -13 ||
        large.lane[3] != 19 || large.lane[4] != -23 || large.lane[5] != -10) return 2;
    if (blocks != 1 || pairs != 1) return 3;
    if (inspect_pair(point, 13) != 22 || pairs != 2) return 4;
    if (inspect_block(series, -3) != -99 || blocks != 2) return 5;
    return pairs != 2 || large.lane[0] != 41 || large.lane[5] != -10;
}
