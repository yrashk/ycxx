#include "api.h"

int initialize(struct Pair *source, int n)
{
    struct Pair { int x; int y; };
    struct Pair *local = source;
    const struct Pair *view = source;
    local->x = n;
    return view->x + source->y;
}

int assign(struct Pair *source, int n)
{
    struct Pair { int x; int y; };
    struct Pair *local = 0;
    Outer *back = 0;
    const struct Pair *view = 0;
    local = source;
    back = local;
    view = source;
    back->y = n;
    return view->y + local->x;
}

int read_only(const struct Pair *source)
{
    struct Pair { int x; int y; };
    const struct Pair *view = source;
    return view->x - view->y;
}
