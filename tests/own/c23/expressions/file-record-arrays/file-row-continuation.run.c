// N3096 6.7.10. With a braced row, resuming at x preserves the previous value of y.
// EXIT: 0
struct P { int x; int y; };

static struct P sy[2] = {{1, 2}, {7, 9}, [1].y = 31, [0].y = 5, 11};
static struct P sx[2] = {{1, 2}, {7, 9}, [1].x = 31, [0].y = 5, 11};

int main(void)
{
    if (sy[0].x != 1 || sy[0].y != 5 || sy[1].x != 11 || sy[1].y != 31) return 1;
    if (sx[0].x != 1 || sx[0].y != 5 || sx[1].x != 11 || sx[1].y != 9) return 2;
    return 0;
}
