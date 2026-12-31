// [basic.stc.auto] and [stmt.block]. Retain only the outer address after block exit.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int nested(int n)
{
    int outer = n;
    {
        int inner = n++;
        int other = n;
        visit(&outer, &inner, &other);
        outer = outer + inner;
    }
    return finish(&outer);
}

int conditional(int n)
{
    Pair outer = {5, 7};
    if (n) {
        Pair a = {n, 11}, b = {n, 11};
        revise(&outer, &a, &b);
        return outer.x + a.x + b.y;
    }
    return outer.y;
}
}
