#include "api.h"

struct Pair forward_pair(int n) {
    return make_pair(n);
}

struct Block forward_block(struct Block input, int n) {
    return shift_block(input, ++n);
}
