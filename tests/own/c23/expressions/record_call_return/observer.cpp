extern "C" {
#include "api.h"
}

static int pairs;
static int blocks;
static int last_step;

extern "C" Pair make_pair(int n) {
    ++pairs;
    return Pair{17 - n, 3 * n};
}

extern "C" Block shift_block(Block input, int step) {
    ++blocks;
    last_step = step;
    input.lane[0] += step;
    input.lane[5] -= step;
    return Block{{input.lane[5], input.lane[0], input.lane[1],
                  input.lane[2], input.lane[3], input.lane[4]}};
}

int main() {
    Pair small = forward_pair(-11);
    if (pairs != 1 || small.x != 28 || small.y != -33) return 1;
    Block source{{13, -21, 34, -55, 89, -144}};
    Block first = forward_block(source, 7);
    if (blocks != 1 || last_step != 8) return 2;
    if (first.lane[0] != -152 || first.lane[1] != 21 || first.lane[2] != -21 ||
        first.lane[3] != 34 || first.lane[4] != -55 || first.lane[5] != 89) return 3;
    if (source.lane[0] != 13 || source.lane[5] != -144) return 4;

    Block second = forward_block(first, -4);
    if (blocks != 2 || last_step != -3) return 5;
    if (second.lane[0] != 92 || second.lane[1] != -155 || second.lane[2] != 21 ||
        second.lane[3] != -21 || second.lane[4] != 34 || second.lane[5] != -55) return 6;
    if (first.lane[0] != -152 || first.lane[5] != 89) return 7;
    return pairs != 1;
}
