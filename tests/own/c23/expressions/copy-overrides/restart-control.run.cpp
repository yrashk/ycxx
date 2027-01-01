// [dcl.init.aggr]. Express the final subobjects explicitly because C++ lacks indexed designators.
// EXIT: 0
#include "restart-types.h"

int main()
{
    P rows[2] = {{1, 5}, {11}};
    Frame frame = {{1, 5}, {11}};
    if (rows[0].x != 1 || rows[0].y != 5) return 1;
    if (rows[1].x != 11 || rows[1].y != 0) return 2;
    if (frame.first.x != 1 || frame.first.y != 5) return 3;
    if (frame.second.x != 11 || frame.second.y != 0) return 4;
    return 0;
}
