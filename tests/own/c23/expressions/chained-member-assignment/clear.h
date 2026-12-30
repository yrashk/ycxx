#include "tally.h"

int clear(struct Tally *p) {
    int x = 17;
    int y = -23;
    x = y = p->wide = p->small = 0;
    return x != 0 || y != 0;
}
