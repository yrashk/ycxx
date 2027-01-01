#include "api.h"

int step(int delta)
{
    struct Pair *p = &(static struct Pair){.y = 17};
    Pair *q = &(static Pair){0, 17};
    p->x = p->x + delta;
    return observe(p, q);
}
