#include "api.h"

int submit(int n)
{
    struct Action direct = {.step = advance, 11, .tag = n};
    struct Action omitted = {.bias = n};
    struct Action empty = {.tag = 7, .step = nullptr};
    struct Action cleared = {.step = retreat, .bias = 19, .step = 0};
    struct Action replaced = {.step = advance, .tag = -3, .step = retreat, n};
    return inspect(&direct, &omitted, &empty, &cleared, &replaced);
}
