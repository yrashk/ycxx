// N3096 6.7.10 example 12 and WG14 DR 413. Observe both untouched siblings.
#include "pair.h"
int main(void)
{
    struct Frame frame = { .first = seed, .second.x = 17, .first.y = 103 };
    struct Pair row[2] = { [1] = seed, [0].y = 19, [1].x = -107 };
    if (frame.first.x != EXPECT_X || frame.first.y != 103) return 1;
    if (frame.second.x != 17 || frame.second.y != 0) return 2;
    if (row[1].x != -107 || row[1].y != EXPECT_Y) return 3;
    return row[0].x != 0 || row[0].y != 19;
}
