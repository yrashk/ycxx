#include "pair.h"

int main(void)
{
    struct P s = {7, 9};
    struct P rows[2] = {{1, 2}, s, [0].y = 5, 11};
    struct Container item = {{1, 2}, s, .first.y = 5, 11};
    if (rows[0].x != 1 || rows[0].y != 5) return 1;
    if (rows[1].x != 11 || rows[1].y != EXPECT_Y) return 2;
    if (item.first.x != 1 || item.first.y != 5) return 3;
    if (item.second.x != 11 || item.second.y != EXPECT_Y) return 4;
    return 0;
}
