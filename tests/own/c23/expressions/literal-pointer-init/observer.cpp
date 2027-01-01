extern "C" {
#include "api.h"
}

static int checks;

extern "C" int inspect_ints(int *p, int *q)
{
    ++checks;
    return p == q || *p != 30 || *q != 23;
}

extern "C" int inspect_pairs(Pair *p, Pair *q)
{
    ++checks;
    if (p == q || p->x != 13 || p->y != 11) return 1;
    return q->x != 29 || q->y != 17;
}

int main()
{
    if (integers(23) || checks != 1) return 1;
    if (records(29) || checks != 2) return 2;
    if (effect(31) != 63 || effect(-37) != -73) return 3;
    return qualified(41) != 60;
}
