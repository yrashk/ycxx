// [dcl.typedef] and [conv.qual]. Use aliases of the same class throughout.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int initialize(Pair *source, int n)
{
    Outer *local = source;
    const Pair *view = source;
    local->x = n;
    return view->x + source->y;
}

int assign(Pair *source, int n)
{
    Pair *local = nullptr;
    Outer *back = nullptr;
    const Pair *view = nullptr;
    local = source;
    back = local;
    view = source;
    back->y = n;
    return view->y + local->x;
}

int read_only(const Pair *source)
{
    const Outer *view = source;
    return view->x - view->y;
}
}
