#include "pair.h"

static int calls;

struct P produce(void)
{
    struct P pair = {11, 13};
    calls++;
    return pair;
}

int main(void)
{
    struct P both[2] = {produce(), 17, 19, [0].x = 31, [0].y = 29};
    if (calls != EXPECT_CALLS) return 1;
    if (both[0].x != 31 || both[0].y != 29) return 2;
    struct Container all = {produce(), 17, 19, .first.x = 31, .first.y = 29};
    if (calls != EXPECT_CALLS + EXPECT_CALLS) return 3;
    if (all.first.x != 31 || all.first.y != 29) return 4;
    return 0;
}
