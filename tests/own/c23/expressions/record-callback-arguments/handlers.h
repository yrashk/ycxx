#include "api.h"

static int calls;

int observe(struct Event copy, struct Event *source) {
    if (&copy == source) return 1;
    source->key = 31;
    copy.delta = copy.delta + copy.key;
    return copy.key != 13 || copy.delta != 8;
}

int combine(struct Pair pair, int index, int seed) {
    if (index != 1) return -1;
    int result = seed + pair.lane[0] - pair.lane[index];
    pair.lane[1] = 23;
    return result;
}

int accumulate(struct Block block, int index, int seed) {
    if (index != calls || block.lane[0] != 2 || block.lane[5] != -13) return -1;
    ++calls;
    int next = 2 * seed + block.lane[index];
    block.lane[0] = seed;
    block.lane[5] = index;
    return next;
}

static int visits;

int track(struct Block block, int first, int second) {
    int expected_first[] = {2, -19, 4, -29};
    int expected_second[] = {-17, 4, -23, 2};
    int index = visits++;
    if (index >= 4 || block.lane[0] != 2 || block.lane[5] != -13) return -1;
    if (first != expected_first[index] || second != expected_second[index]) return -1;
    return visits;
}
