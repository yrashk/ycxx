// [dcl.typedef] and [basic.scope.block]. Keep the class and alias spellings distinct.
// PEER: observer.cpp
// EXIT: 0
#include "outer.h"

extern "C" int completed(int n)
{
    struct T;
    typedef T Alias;
    struct T { int value; };
    Alias item = {n};
    return item.value;
}

extern "C" int pair_sum(int n)
{
    typedef struct { int x; int y; } A;
    A pair = {n, 7};
    return pair.x + pair.y;
}

extern "C" int choice(int n)
{
    typedef union { int code; int alternate; } Choice;
    Choice item = {n};
    return item.code;
}

extern "C" int restore(int n)
{
    {
        struct Inner { int inner; };
        typedef Inner Entry;
        Entry local = {n};
        n = local.inner + 11;
    }
    Entry outer = {n, 13};
    return outer.head + outer.tail;
}
