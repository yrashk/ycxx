#include "api.h"

struct Block summary(struct Block block, int delta) {
    for (int i = 0; i < LANES; ++i)
        block.lane[i] += delta + i;
    return block;
}

struct Five adjust(int a, int b, int c, int d, int e, int f, int g, int h, int i,
                   struct Five value, int tail) {
    value.lane[0] += a - b;
    value.lane[1] += c - d;
    value.lane[2] += e - f;
    value.lane[3] += g - h;
    value.lane[4] += i - tail;
    return value;
}

struct Four snapshot(const struct Four value) {
    return value;
}

struct Triple shift(int before, struct Triple value, int after) {
    value.lane[0] += before;
    value.lane[2] += after;
    return value;
}

struct Pair update(struct Pair block, int delta) {
    for (int i = 0; i < 2; ++i)
        block.lane[i] += delta + i;
    return block;
}

struct Single negate(struct Single value) {
    value.lane[0] = -value.lane[0];
    return value;
}

struct Event advance(struct Event event) {
    event.time = event.time + event.change;
    return event;
}
