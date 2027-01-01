// [dcl.init.aggr]. State the final values because C++ lacks overriding designators.
// EXIT: 0
struct P { int x; int y; };

static struct P sy[2] = {{1, 5}, {11, 31}};
static struct P sx[2] = {{1, 5}, {11, 9}};

int main(void)
{
    if (sy[0].x != 1 || sy[0].y != 5 || sy[1].x != 11 || sy[1].y != 31) return 1;
    if (sx[0].x != 1 || sx[0].y != 5 || sx[1].x != 11 || sx[1].y != 9) return 2;
    return 0;
}
