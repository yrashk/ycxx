#include "pair.h"

extern Pair rows[2];
struct P rows[2] = {{11, 13}, {17, 19}};

int main(void)
{
    if (sizeof rows != 16) return 1;
    if (rows[0].x != 11 || rows[0].y != 13) return 2;
    if (rows[1].x != 17 || rows[1].y != 19) return 3;
    return 0;
}
