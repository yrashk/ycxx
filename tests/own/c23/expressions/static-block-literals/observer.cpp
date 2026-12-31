extern "C" {
#include "api.h"
}

static int *first;
static int *second;
static int calls;

extern "C" int compare(int *p, int *q)
{
    if (!p || !q || p == q) return 1;
    if (calls && (p != first || q != second)) return 2;
    first = p;
    second = q;
    ++calls;
    *q = *q + 7;
    return 0;
}

int main()
{
    if (direct() != 5) return 4;
    if (visit(4) || calls != 1 || *first != 7 || *second != 10) return 1;
    *first = 31;
    *second = -11;
    if (visit(6) || calls != 2 || *first != 37 || *second != -4) return 2;
    return visit(-5) || calls != 3 || *first != 32 || *second != 3;
}
