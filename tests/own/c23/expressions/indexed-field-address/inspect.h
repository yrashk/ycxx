#include "api.h"

static int calls;

int inspect(const struct Grid *p, const unsigned short *slot, const int *weight) {
    ++calls;
    if (slot != &p->codes[1][3] || weight != &p->weights[1]) return 1;
    if (p->prefix) return *slot != 60013 || *weight != -29;
    return *slot != 0 || *weight != 0;
}

int ends(const struct Grid *p, const unsigned short *limit, const int *end) {
    ++calls;
    int row = p->prefix ? 1 : 0;
    return limit != p->codes[row] + 5 || end != p->weights + 3;
}
