// N3096 6.7.10 example 12, reverse order. The later copy replaces both fields.
// EXIT: 0
#include "pair.h"
int main(void)
{
    struct Frame frame = { .first.x = 87, .second.y = 71, .first = seed };
    struct Pair row[2] = { [1].y = 89, [0].x = 53, [1] = seed };
    if (frame.first.x != -43 || frame.first.y != 61) return 1;
    if (frame.second.x != 0 || frame.second.y != 71) return 2;
    if (row[1].x != -43 || row[1].y != 61) return 3;
    return row[0].x != 53 || row[0].y != 0;
}
