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
