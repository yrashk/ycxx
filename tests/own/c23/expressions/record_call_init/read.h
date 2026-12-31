#include "api.h"

int read_pair(int n) {
    struct Pair value = make_pair(n);
    return 3 * value.first - value.second;
}

int read_block(int n) {
    struct Block value = make_block(n);
    return value.lane[0] - value.lane[1] + 2 * value.lane[2]
         - 3 * value.lane[3] + 5 * value.lane[4] + 7 * value.lane[5];
}

int read_wide(int n) {
    struct Block value = wide(n++, 7);
    if (n != value.lane[0] + 1) return -1;
    return value.lane[0] + value.lane[1] + value.lane[2]
         + value.lane[3] + value.lane[4] + value.lane[5];
}
