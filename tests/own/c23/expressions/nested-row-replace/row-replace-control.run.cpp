// [dcl.init.aggr]. Spell out the final rows because C++ has no array designators.
// EXIT: 0
struct Pair { int x; int y; };
struct Frame { struct Pair rows[2]; int tail; };

int main(void)
{
    struct Frame frame = {{{.y = 29}, {17, 19}}, 23};
    if (frame.rows[0].x != 0) return 1;
    if (frame.rows[0].y != 29) return 2;
    if (frame.rows[1].x != 17) return 3;
    if (frame.rows[1].y != 19) return 4;
    return frame.tail != 23;
}
