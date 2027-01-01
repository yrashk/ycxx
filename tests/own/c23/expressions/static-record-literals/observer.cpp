extern "C" {
#include "api.h"
}

static Pair *first;
static Pair *second;
static int calls;

extern "C" int observe(Pair *p, Pair *q)
{
    if (!p || !q || p == q) return 1;
    if (calls && (p != first || q != second)) return 2;
    first = p;
    second = q;
    ++calls;
    return 0;
}

int main()
{
    if (direct() != 9) return 4;
    if (step(7) || calls != 1 || first->x != 7 || first->y != 17) return 1;
    if (second->x || second->y != 17) return 2;
    first->y = -19;
    second->x = 29;
    second->y = 31;
    if (step(11) || calls != 2 || first->x != 18 || first->y != -19) return 3;
    return second->x != 29 || second->y != 31;
}
