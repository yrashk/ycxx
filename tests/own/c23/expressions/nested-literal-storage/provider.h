#include "api.h"

int nested(int n)
{
    int *outer = &(int){n};
    {
        int *inner = &(int){n++};
        visit(outer, inner, &(int){n});
        *outer = *outer + *inner;
    }
    return finish(outer);
}

int conditional(int n)
{
    struct Pair *outer = &(struct Pair){5, 7};
    if (n) {
        struct Pair *a = &(struct Pair){n, 11}, *b = &(struct Pair){n, 11};
        revise(outer, a, b);
        return outer->x + a->x + b->y;
    }
    return outer->y;
}
