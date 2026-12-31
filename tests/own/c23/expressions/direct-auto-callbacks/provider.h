#include "api.h"

int direct(int n)
{
    int (*op)(int) = increment;
    return op(n);
}

int replace(Action fn, int n)
{
    int (*op)(int) = fn;
    int (*const saved)(int) = op;
    int first = op(n);
    op = reflect;
    int second = op(first);
    op = saved;
    return op(second);
}

int shadow(Action fn, int n)
{
    int (*op)(int) = fn;
    int value = op(n);
    {
        int (*const op)(int) = increment;
        value = op(value);
    }
    return op(value);
}
