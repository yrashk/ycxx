#include "api.h"

int first(void)
{
    static union Slot state = {13};
    return inspect_count(&state);
}

int second(void)
{
    static Slot state = {.flags = -7};
    return inspect_flags(&state);
}

int local(int n)
{
    Slot state = {.flags = n};
    return inspect_local(&state);
}

int copy(int n)
{
    Slot state = {n};
    return inspect_copy(&state);
}
