#include "api.h"

int publish(Report report) {
    struct Event event = {13, -5};
    if (report(event, &event)) return 1;
    return event.key != 31 || event.delta != -5;
}

int apply(ReadPair read, struct Pair pair, int seed) {
    pair.lane[0] = pair.lane[0] + 3;
    int result = read(pair, 1, seed);
    if (pair.lane[0] != 10 || pair.lane[1] != -11) return -1;
    return result;
}

int fold(Visit visit, struct Block block, int seed) {
    for (int i = 0; i < 6; ++i) {
        seed = visit(block, i, seed);
    }
    if (block.lane[0] != 2 || block.lane[5] != -13) return -1;
    return seed;
}
