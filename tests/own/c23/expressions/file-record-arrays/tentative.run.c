// N3096 6.2.7 and 6.9.2. Two tentative definitions complete one zero-initialized array.
// EXIT: 0
#include "pair.h"

extern struct P rows[2];
Pair rows[2];
struct P rows[2];

int main(void)
{
    if (sizeof rows != 16) return 1;
    if (rows[0].x != 0 || rows[0].y != 0) return 2;
    if (rows[1].x != 0 || rows[1].y != 0) return 3;
    return 0;
}
