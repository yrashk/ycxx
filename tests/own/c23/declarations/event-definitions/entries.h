#include "api.h"

int read_tick(struct Tick tick) {
    return tick.value;
}

int push(struct Event *original, struct Event item) {
    item.change = item.change + item.time;
    return inspect(original, &item);
}

int weigh(const struct Triple item) {
    return item.x - 2 * item.y + 3 * item.z;
}

int snapshot(int bias, Block item) {
    struct Quad copy = item;
    item.a = bias;
    return item.a + copy.a - copy.b + 2 * copy.c - 3 * copy.d;
}
