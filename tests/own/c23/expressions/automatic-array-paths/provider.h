#include "api.h"

int flat(int n)
{
    struct Row row = {3, 5, n, 7, 11};
    return inspect(&row);
}

int onward(int n)
{
    struct Row row = {.a[1] = n + 1, 13, 17};
    return inspect(&row);
}

int interrupt(int n)
{
    struct Row row = {19, n, .end = 23};
    return inspect(&row);
}

int replace(int n)
{
    struct Row row = {.a[2] = 29, .a = {n}, 31};
    return inspect(&row);
}

int patch(int n)
{
    struct Row row = {.a = {37, 41, 43}, .a[1] = n};
    return inspect(&row);
}
