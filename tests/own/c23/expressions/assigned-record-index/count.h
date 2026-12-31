#include "api.h"

void count_pair(struct Sample *base, int *counts, int i) {
    struct Sample *view;
    view = select_samples(1, base);
    counts[view[i++].bucket]++;
    counts[view[i].bucket]++;
}

void count_run(struct Sample *base, int *counts) {
    struct Sample *view;
    view = select_samples(1, base);
    for (int i = 0; i < 3; ++i)
        counts[view[i].bucket]++;
    view[0].bucket = 1;
}

void repeat_run(struct Sample *base, int *counts, int rounds) {
    if (rounds < 0) return;
    if (rounds > 0) {
        const struct Sample *view;
        view = select_samples(1, base);
        while (rounds > 0) {
            for (int i = 0; i < 3; ++i) {
                counts[view[i].bucket]++;
            }
            --rounds;
        }
    }
}
