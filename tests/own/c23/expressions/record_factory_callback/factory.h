#include "api.h"

struct Pair forward_pair(PairFactory make, int n) {
    return make(n);
}

struct Block forward_block(struct Block (*make)(int), int n) {
    return make(n);
}

int inspect_pair(struct Pair (*make)(int), int n) {
    struct Pair result = make(n);
    return result.x - 2 * result.y;
}

int inspect_block(BlockFactory make, int n) {
    struct Block result = make(n);
    return result.lane[0] - result.lane[1] + result.lane[2]
         - result.lane[3] + result.lane[4] - result.lane[5];
}
