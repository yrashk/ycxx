extern "C" {
#include "api.h"
}

static int pairs;
static int blocks;
static int rotations;

extern "C" Pair make_pair(int n) {
    ++pairs;
    return Pair{n - 4, 2 * n};
}

extern "C" Block make_block(int n) {
    ++blocks;
    return Block{{n, 17, -23, 37, -41, n + 5}};
}

extern "C" Block rotate_block(Block input) {
    ++rotations;
    return Block{{input.lane[5], input.lane[0], input.lane[1],
                  input.lane[2], input.lane[3], input.lane[4]}};
}

int main() {
    Pair first = local_pair(-13);
    if (pairs != 1 || first.x != -17 || first.y != -26) return 1;
    Pair second = local_pair(19);
    if (pairs != 2 || second.x != 22 || second.y != 38) return 2;

    Block early = local_block(-29);
    if (blocks != 1 || rotations != 0) return 3;
    Block changed = local_block(31);
    if (blocks != 2 || rotations != 1) return 4;
    if (changed.lane[0] != 36 || changed.lane[1] != 31 || changed.lane[2] != 17 ||
        changed.lane[3] != -23 || changed.lane[4] != 37 || changed.lane[5] != -41) return 5;
    if (early.lane[0] != -29 || early.lane[1] != 17 || early.lane[2] != -23 ||
        early.lane[3] != 37 || early.lane[4] != -41 || early.lane[5] != -24) return 6;
    return first.x != -17 || first.y != -26;
}
