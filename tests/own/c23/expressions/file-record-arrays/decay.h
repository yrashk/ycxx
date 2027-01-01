#include "pair.h"

struct P rows[2] = {{41, 43}, {47, 53}};
static Pair local[2] = {{59, 61}, {67, 71}};

int read_second(struct P *p)
{
    return p[1].y;
}

int main(void)
{
    if (read_second(rows) != 53) return 1;
    return read_second(local) != 71;
}
