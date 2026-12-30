#include "api.h"

long long relay(struct Pair pair, int index, long long value, Read read) {
    value = read(pair, index++, value);
    return read(pair, index, value);
}

long long fold(struct Block block, int count, long long seed, Visit visit) {
    for (int i = 0; i < count; ++i)
        seed = visit(block, i, seed);
    return seed;
}
