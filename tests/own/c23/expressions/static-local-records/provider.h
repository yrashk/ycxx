#include "api.h"

enum { Initial = 3 };

int first(void)
{
    static struct Pair state = {.b = Initial};
    return inspect_first(&state);
}

int second(void)
{
    static struct Pair state = {11, .a = 13, -17};
    return inspect_second(&state);
}
