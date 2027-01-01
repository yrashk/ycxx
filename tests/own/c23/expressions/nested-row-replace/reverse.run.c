// N3096 6.7.10. Designating an earlier row leaves both omitted fields zero.
// EXIT: 0
struct Pair { int x; int y; };
struct Frame { struct Pair a[2]; };

int main(void)
{
    struct Frame frame = {.a[1].x = 4, .a[0].y = 7};
    if (frame.a[0].x != 0) return 1;
    if (frame.a[0].y != 7) return 2;
    if (frame.a[1].x != 4) return 3;
    return frame.a[1].y != 0;
}
