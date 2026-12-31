#include "api.h"

int replace_pair(int n) {
    struct Pair value = {-3, 41};
    value = split(n);
    return value.left - 3 * value.right;
}

int replace_block(int n) {
    struct Block value = make_block(n);
    value = reverse_block(value);
    return value.lane[0] + 2 * value.lane[1] - 3 * value.lane[2]
         + value.lane[3] - 2 * value.lane[4] + 5 * value.lane[5];
}
