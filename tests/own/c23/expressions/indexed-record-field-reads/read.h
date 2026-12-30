#include "api.h"

static struct Chain published = {};

int check(void) {
    struct Chain working = {};
    if (working.entries[0].mark != 0U || working.entries[2].delta != 0) return 1;
    if (published.entries[1].mark != 0U || published.entries[2].delta != 0) return 2;
    if (populate(&working)) return 3;
    int i = 1;
    unsigned int mark = working.entries[i++].mark;
    if (i != 2 || mark != 0xf1234567U) return 4;
    return working.entries[i].delta != -29;
}

int sample(const struct Chain *chain, int i) {
    int delta = chain->entries[i++].delta;
    return 100 * i + delta;
}
