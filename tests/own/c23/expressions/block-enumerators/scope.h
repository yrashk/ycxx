#include "bounds.h"

void measure(int *inside, int *outside)
{
    {
        enum { Limit = Limit + 2, Next, Final = Next + 1 };
        *inside = Final;
    }
    *outside = Limit;
}

int restore(int value)
{
    int result = 0;
    {
        enum { value = -7, Upper = value + 11 };
        if (Upper > 0)
            result = value;
    }
    return result + value;
}
