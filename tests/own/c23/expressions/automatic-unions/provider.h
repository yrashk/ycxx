#include "api.h"

int cleared(void)
{
    union Count item = {};
    return inspect_count(&item);
}

int positional(int n)
{
    union Count item = {n - 7};
    return inspect_count(&item);
}

int designated(int n)
{
    union Count item = {.value = n + 13};
    return inspect_count(&item);
}

int converted(int n)
{
    union Byte item = {.code = n};
    if (sizeof item != sizeof(int)) return 1;
    if (alignof(union Byte) != alignof(int)) return 2;
    return inspect_byte(&item);
}
