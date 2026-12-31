#include "api.h"

struct Pair local_pair(int n) {
    struct Pair value = make_pair(n);
    if (n < 0) return value;
    value.x = value.x + 7;
    return value;
}

struct Block local_block(int n) {
    struct Block value = make_block(n);
    if (n < 0) return value;
    value = rotate_block(value);
    return value;
}
