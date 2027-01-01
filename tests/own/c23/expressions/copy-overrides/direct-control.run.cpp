// [dcl.init.aggr] and [expr.assign]. Apply the field update after the copy in C++.
// EXIT: 0
#include "pair.h"

static int calls;

P produce()
{
    P pair = {11, 13};
    calls++;
    return pair;
}

int main()
{
    P source = {11, 13};
    P rows[2] = {source, 17, 19};
    Container item = {produce(), 17, 19};
    rows[0].y = 29;
    item.first.y = 29;
    if (calls != 1) return 1;
    if (rows[0].x != 11 || rows[0].y != 29) return 2;
    if (item.first.x != 11 || item.first.y != 29) return 3;
    P first[2] = {produce(), 17, 19};
    first[0].x = 29;
    if (calls != 2) return 4;
    if (first[0].x != 29 || first[0].y != 13) return 5;
    return 0;
}
