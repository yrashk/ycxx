#include "restart-types.h"

static int calls;

struct P produce(void)
{
    struct P p = {7, 9};
    calls++;
    return p;
}

int main(void)
{
    struct P y[2] = {{1, 2}, produce(), [1].y = 31, [0].y = 5, 11};
    if (calls != 0) return 1;
    if (y[0].x != 1 || y[0].y != 5) return 2;
    if (y[1].x != 11 || y[1].y != EXPECT_Y) return 3;

    struct P x[2] = {{1, 2}, produce(), [1].x = 31, [0].y = 5, 11};
    if (calls != 0) return 4;
    if (x[0].x != 1 || x[0].y != 5) return 5;
    if (x[1].x != 11 || x[1].y != 0) return 6;

    struct Frame a = {{1, 2}, produce(), .second.y = 31, .first.y = 5, 11};
    if (calls != 0) return 7;
    if (a.first.x != 1 || a.first.y != 5) return 8;
    if (a.second.x != 11 || a.second.y != EXPECT_Y) return 9;

    struct Frame b = {{1, 2}, produce(), .second.x = 31, .first.y = 5, 11};
    if (calls != 0) return 10;
    if (b.first.x != 1 || b.first.y != 5) return 11;
    if (b.second.x != 11 || b.second.y != 0) return 12;
    return 0;
}
