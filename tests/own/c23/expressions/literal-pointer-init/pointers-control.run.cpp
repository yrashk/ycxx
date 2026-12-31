// [basic.stc.auto] and [dcl.init]. Name the corresponding automatic objects in C++.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int integers(int n)
{
    int a = n, b = n;
    int *p = &a, *q = &b;
    *p = n + 7;
    return inspect_ints(p, q);
}

int records(int n)
{
    Pair a = {n, 11}, b = {n, 11};
    Pair *p = &a, *q = &b;
    p->x = 13;
    q->y = 17;
    return inspect_pairs(p, q);
}

int effect(int n)
{
    int a = n++;
    int *p = &a;
    return *p + n;
}

int qualified(int n)
{
    int a = n;
    Pair b = {0, 19};
    const int *p = &a;
    const Pair *q = &b;
    return *p + q->x + q->y;
}
}
