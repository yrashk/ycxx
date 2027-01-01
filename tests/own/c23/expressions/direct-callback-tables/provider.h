#include "api.h"

int (*table[3])(int value) = {first, nullptr, &second};
int (*const locked[2])(int) = {second, first};
int (*empty[2])(int);

int global_step(int i, int n)
{
    return table[i](n);
}

int fixed_step(int i, int n)
{
    return locked[i](n);
}

int local_step(Hook fn, int i, int n)
{
    int (*local[2])(int) = {fn, second};
    return local[i](n);
}

int local_fixed(int i, int n)
{
    int (*const saved[2])(int) = {second, first};
    return saved[i](n);
}
