// [dcl.init.aggr]. Spell out replacement of the second row after elision resumes.
// EXIT: 0
#include "pair.h"

int main()
{
    P s = {7, 9};
    P rows[2] = {{1, 2}, s};
    Container item = {{1, 2}, s};
    rows[0].y = 5;
    rows[1] = P{11, 0};
    item.first.y = 5;
    item.second = P{11, 0};
    if (rows[0].x != 1 || rows[0].y != 5) return 1;
    if (rows[1].x != 11 || rows[1].y != 0) return 2;
    if (item.first.x != 1 || item.first.y != 5) return 3;
    if (item.second.x != 11 || item.second.y != 0) return 4;
    return 0;
}
