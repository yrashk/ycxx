#include "outer.h"

int completed(int n)
{
    struct T;
    typedef struct T T;
    struct T { int value; };
    typedef struct T T;
    T item = {n};
    return item.value;
}

int pair_sum(int n)
{
    typedef struct { int x; int y; } A;
    A pair = {n, 7};
    return pair.x + pair.y;
}

int choice(int n)
{
    typedef union { int code; int alternate; } Choice;
    Choice item = {n};
    return item.code;
}

int restore(int n)
{
    {
        typedef struct { int inner; } Entry;
        Entry local = {n};
        n = local.inner + 11;
    }
    Entry outer = {n, 13};
    return outer.head + outer.tail;
}
