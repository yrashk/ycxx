#include "pair.h"

static struct P rows[2] = {{11, 13}, {17, 19}};
Pair flat[2] = {23, 29, 31, 37};
static Pair blank[2] = {};
struct P empty[2] = {};

int main(void)
{
    if (sizeof rows != 16) return 1;
    if (sizeof flat != 16) return 2;
    if (rows[0].x != 11 || rows[0].y != 13) return 3;
    if (rows[1].x != 17 || rows[1].y != 19) return 4;
    if (flat[0].x != 23 || flat[0].y != 29) return 5;
    if (flat[1].x != 31 || flat[1].y != 37) return 6;
    if (blank[0].x || blank[0].y || blank[1].x || blank[1].y) return 7;
    if (empty[0].x || empty[0].y || empty[1].x || empty[1].y) return 8;
    return 0;
}
