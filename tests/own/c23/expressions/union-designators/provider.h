#include "api.h"

int shrink(int n)
{
    union Narrow item = {19, .byte = n,};
    return inspect_byte(&item);
}

int extend(int n)
{
    union Wide item = {.byte = n, .full = n + 3};
    return inspect_full(&item);
}

int switch_back(int n)
{
    union Pair item = {.other = 23, .left = n};
    return inspect_left(&item);
}

int switch_out(int n)
{
    union Pair item = {.left = 29, .other = effect(31), .other = effect(n)};
    return inspect_other(&item);
}
