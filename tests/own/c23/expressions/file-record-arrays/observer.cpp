#include "pair.h"

extern "C" {
extern struct P rows[2];
extern Pair selected[2];
}

int main()
{
    if (rows[0].x != 11 || rows[0].y != 13) return 1;
    if (rows[1].x != 17 || rows[1].y != 19) return 2;
    if (selected[0].x != 23 || selected[0].y != 0) return 3;
    if (selected[1].x != 0 || selected[1].y != 29) return 4;
    return 0;
}
