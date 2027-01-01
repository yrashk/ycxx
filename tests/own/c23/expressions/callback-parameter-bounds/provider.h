#include "api.h"

int fixed(int n)
{
    int (*op)(int a[2]) = inc;
    return op(&n);
}

int omitted(int *p)
{
    int (*op)(int a[]) = inc;
    return op(p);
}

int local_bound(int *p)
{
    enum { Count = Width + 1 };
    int (*const op)(int a[Count]) = inc;
    return op(p);
}

int shadow(int *p)
{
    {
        enum { Width = 7 };
        int (*op)(int a[Width]) = inc;
        op(p);
    }
    int (*again)(int a[Width]) = inc;
    return again(p);
}
