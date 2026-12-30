#include "api.h"

void dispatch(void) {
    struct Bin bins[4];
    struct Bin *chosen;
    chosen = pick_bin(2, bins);
    stamp(chosen, 43);
}

void nested(void) {
    struct Bin bins[4];
    struct Bin *chosen;
    {
        chosen = pick_bin(1, bins);
        {
            stamp(chosen, 67);
        }
    }
}

void conditional(int skip, int value) {
    struct Bin bins[4];
    if (skip) {
        value = 0;
    } else {
        struct Bin *q;
        q = pick_bin(1, bins);
        while (value < 71) {
            value = value + 1;
        }
        stamp(q, value);
    }
}
