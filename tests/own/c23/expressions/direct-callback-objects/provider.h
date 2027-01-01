#include "api.h"

int (*first)(int value) = raise_value, (*const fixed)(int) = &lower_value, (*last)(int) = nullptr;
int (*pending)(int);
Operation other = lower_value;

int apply_first(int n)
{
    return first(n);
}

int apply_fixed(int n)
{
    return fixed(n);
}

int apply_last(int n)
{
    return last(n);
}
