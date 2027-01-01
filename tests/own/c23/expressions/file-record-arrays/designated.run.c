// N3096 6.7.10. Select a row or its field and resume in declaration order.
// EXIT: 0
#include "pair.h"

struct P rows[2] = {[1].x = 4, [0].y = 7};
static Pair slots[2] = {[0].y = 13, 17, 19};

int main(void)
{
    if (rows[0].x != 0 || rows[0].y != 7) return 1;
    if (rows[1].x != 4 || rows[1].y != 0) return 2;
    if (slots[0].x != 0 || slots[0].y != 13) return 3;
    if (slots[1].x != 17 || slots[1].y != 19) return 4;
    return 0;
}
