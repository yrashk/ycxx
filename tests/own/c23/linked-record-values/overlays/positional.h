// N3096 6.7.10. The linked expression fills one complete element before brace elision.
#include "pair.h"
int main(void)
{
    struct Pair row[2] = { seed, 19, 41 };
    struct Frame frame = { 7, 11, seed };
    if (row[0].x != -43 || row[0].y != 61) return 1;
    if (row[1].x != 19 || row[1].y != 41) return 2;
    if (frame.first.x != 7 || frame.first.y != 11) return 3;
    return frame.second.x != -43 || frame.second.y != 61;
}
