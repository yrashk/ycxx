#include "api.h"

int integers(int n)
{
    int *p = &(int){n}, *q = &(int){n};
    *p = n + 7;
    return inspect_ints(p, q);
}

int records(int n)
{
    struct Pair *p = &(struct Pair){n, 11}, *q = &(struct Pair){n, 11};
    p->x = 13;
    q->y = 17;
    return inspect_pairs(p, q);
}

int effect(int n)
{
    int *p = &(int){n++};
    return *p + n;
}

int qualified(int n)
{
    const int *p = &(int){n};
    const struct Pair *q = &(struct Pair){.y = 19};
    return *p + q->x + q->y;
}
