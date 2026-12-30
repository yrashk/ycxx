#include "api.h"

int adjust(struct Meter *base, int i) {
    struct Meter *view = base;
    int a = view[i++].level++;
    int b = ++view[i++].level;
    int c = view[i++].level--;
    int d = --view[i++].level;
    if (i != 5) return 1;
    if (a != -7 || b != 14) return 2;
    if (c != 19 || d != -24) return 3;
    return 0;
}

int wrap(struct Meter *base) {
    int upper = ++base[1].ticks;
    int lower = --base[2].ticks;
    if (upper != 0) return 1;
    if (lower != (unsigned char)-1) return 2;
    return 0;
}

int local_steps(void) {
    struct Meter local[2] = {};
    local[0].level++;
    --local[1].level;
    if (local[0].level != 1) return 1;
    return local[1].level != -1;
}
