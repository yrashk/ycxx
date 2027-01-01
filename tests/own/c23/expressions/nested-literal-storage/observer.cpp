extern "C" {
#include "api.h"
}

static int *saved_outer;
static int visits;
static int finishes;
static int revisions;
static bool failed;

extern "C" void visit(int *outer, int *inner, int *other)
{
    ++visits;
    if (outer == inner || inner == other || other == outer) failed = true;
    if (*outer != 13 || *inner != 13 || *other != 14) failed = true;
    saved_outer = outer;
    *outer = 17;
    *inner = 19;
    *other = 23;
}

extern "C" int finish(int *outer)
{
    ++finishes;
    if (saved_outer != outer) failed = true;
    saved_outer = nullptr;
    return *outer;
}

extern "C" void revise(Pair *outer, Pair *a, Pair *b)
{
    ++revisions;
    if (outer == a || outer == b || a == b) failed = true;
    if (outer->x != 5 || outer->y != 7) failed = true;
    if (a->x != 29 || a->y != 11 || b->x != 29 || b->y != 11) failed = true;
    outer->x = 31;
    a->x = 37;
    b->y = 41;
    if (outer->y != 7 || a->y != 11 || b->x != 29) failed = true;
}

int main()
{
    if (nested(13) != 36 || visits != 1 || finishes != 1) return 1;
    if (conditional(0) != 7 || revisions != 0) return 2;
    if (conditional(29) != 109 || revisions != 1) return 3;
    return failed;
}
