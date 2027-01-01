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
    Container both = {produce(), 17, 19};
    both.first.x = 31;
    both.first.y = 29;
    if (calls != 1) return 1;
    if (both.first.x != 31 || both.first.y != 29) return 2;
    return 0;
}
