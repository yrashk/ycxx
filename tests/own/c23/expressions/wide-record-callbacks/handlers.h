#include "api.h"

static int reads;
static int visits;

long long inspect(struct Pair pair, int index, long long value) {
    if (index != reads++ || pair.lane[0] != -7 || pair.lane[1] != 11) return 0;
    pair.lane[0] = 71;
    if (index == 0 && value == -0x1234567800000003LL) return 0x3456789a00000005LL;
    if (index == 1 && value == 0x3456789a00000005LL) return -0x56789abc00000007LL;
    return 0;
}

long long accumulate(struct Block block, int index, long long seed) {
    int expected[] = {2, -3, 5, -7, 11, -13};
    if (index != visits++ || index < 0 || index >= 6) return 0;
    if (block.lane[0] != 2 || block.lane[index] != expected[index]) return 0;
    long long next = seed + block.lane[index];
    block.lane[0] = 73;
    return next;
}
