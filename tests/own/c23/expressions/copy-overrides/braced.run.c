// N3096 6.7.10. With a braced row, resuming at x preserves the previous value of y.
// EXIT: 0
#include "restart-types.h"

static struct Frame sa = {{1, 2}, {7, 9}, .second.y = 31, .first.y = 5, 11};
static struct Frame sb = {{1, 2}, {7, 9}, .second.x = 31, .first.y = 5, 11};

int main(void)
{
    static struct P sy[2] = {{1, 2}, {7, 9}, [1].y = 31, [0].y = 5, 11};
    static struct P sx[2] = {{1, 2}, {7, 9}, [1].x = 31, [0].y = 5, 11};
    struct P y[2] = {{1, 2}, {7, 9}, [1].y = 31, [0].y = 5, 11};
    struct P x[2] = {{1, 2}, {7, 9}, [1].x = 31, [0].y = 5, 11};
    struct Frame a = {{1, 2}, {7, 9}, .second.y = 31, .first.y = 5, 11};
    struct Frame b = {{1, 2}, {7, 9}, .second.x = 31, .first.y = 5, 11};

    if (sy[0].x != 1 || sy[0].y != 5 || sy[1].x != 11 || sy[1].y != 31) return 1;
    if (sx[0].x != 1 || sx[0].y != 5 || sx[1].x != 11 || sx[1].y != 9) return 2;
    if (sa.first.x != 1 || sa.first.y != 5 || sa.second.x != 11 || sa.second.y != 31) return 3;
    if (sb.first.x != 1 || sb.first.y != 5 || sb.second.x != 11 || sb.second.y != 9) return 4;
    if (y[0].x != 1 || y[0].y != 5 || y[1].x != 11 || y[1].y != 31) return 5;
    if (x[0].x != 1 || x[0].y != 5 || x[1].x != 11 || x[1].y != 9) return 6;
    if (a.first.x != 1 || a.first.y != 5 || a.second.x != 11 || a.second.y != 31) return 7;
    if (b.first.x != 1 || b.first.y != 5 || b.second.x != 11 || b.second.y != 9) return 8;
    return 0;
}
