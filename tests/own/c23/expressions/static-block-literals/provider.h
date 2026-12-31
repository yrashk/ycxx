#include "api.h"

int visit(int delta)
{
    int *p = &(static int){3};
    int *q = &(static int){3};
    *p = *p + delta;
    return compare(p, q);
}
