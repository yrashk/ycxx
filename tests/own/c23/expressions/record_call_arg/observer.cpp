extern "C" {
#include "api.h"
}

static int pairs;
static int blocks;
static int consumed;

extern "C" Pair make_pair(int n) {
    ++pairs;
    return Pair{n, 19 - n};
}

extern "C" Block make_block(int n) {
    ++blocks;
    return Block{{n, 17, -31, 43, -59, n + 23}};
}

extern "C" int consume_pair(Pair input, int offset) {
    ++consumed;
    return input.first - input.last + offset;
}

extern "C" int consume_block(Block input, int offset) {
    ++consumed;
    if (input.lane[1] != 17 || input.lane[2] != -31 ||
        input.lane[3] != 43 || input.lane[4] != -59) return -1;
    return input.lane[0] + input.lane[5] - offset;
}

extern "C" int alternate_pair(Pair input, int offset) {
    ++consumed;
    return input.last - input.first + offset;
}

extern "C" int alternate_block(Block input, int offset) {
    ++consumed;
    if (input.lane[1] != 17 || input.lane[2] != -31 ||
        input.lane[3] != 43 || input.lane[4] != -59) return -1;
    return input.lane[0] + input.lane[5] + offset;
}

int main() {
    if (direct_pair(15) != 16 || pairs != 1 || consumed != 1) return 1;
    if (direct_block(-13) != -10 || blocks != 1 || consumed != 2) return 2;
    if (apply_pair(alternate_pair, 7) != 14 || pairs != 2 || consumed != 3) return 3;
    if (apply_block(alternate_block, 8) != 52 || blocks != 2 || consumed != 4) return 4;
    return pairs != 2 || blocks != 2;
}
