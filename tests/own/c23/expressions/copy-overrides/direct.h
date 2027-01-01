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
    struct P source = {11, 13};
    struct P rows[2] = {source, 17, 19, [0].y = 29};
    struct Container item = {source, 17, 19, .first.y = 29};
    if (rows[0].x != EXPECT_X || rows[0].y != 29) return 1;
    if (rows[1].x != 17 || rows[1].y != 19) return 2;
    if (item.first.x != EXPECT_X || item.first.y != 29) return 3;
    if (item.second.x != 17 || item.second.y != 19) return 4;

    struct P returned[2] = {produce(), 17, 19, [0].y = 29};
    if (calls != EXPECT_CALLS) return 5;
    if (returned[0].x != EXPECT_X || returned[0].y != 29) return 6;
    struct Container called = {produce(), 17, 19, .first.y = 29};
    if (calls != EXPECT_CALLS + EXPECT_CALLS) return 7;
    if (called.first.x != EXPECT_X || called.first.y != 29) return 8;

    calls = 0;
    struct P first[2] = {produce(), 17, 19, [0].x = 29};
    if (calls != EXPECT_CALLS) return 9;
    if (first[0].x != 29 || first[0].y != EXPECT_Y) return 10;
    struct Container changed = {produce(), 17, 19, .first.x = 29};
    if (calls != EXPECT_CALLS + EXPECT_CALLS) return 11;
    if (changed.first.x != 29 || changed.first.y != EXPECT_Y) return 12;
    return 0;
}
