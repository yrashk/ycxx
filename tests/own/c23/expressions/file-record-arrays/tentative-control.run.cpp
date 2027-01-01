// [basic.def] and [basic.start.static]. C++ uses one definition and repeated declarations.
// EXIT: 0
#include "pair.h"

extern struct P rows[2];
extern Pair rows[2];
struct P rows[2];

int main()
{
    if (sizeof rows != 16) return 1;
    if (rows[0].x != 0 || rows[0].y != 0) return 2;
    if (rows[1].x != 0 || rows[1].y != 0) return 3;
    return 0;
}
