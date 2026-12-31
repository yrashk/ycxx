// N3096 6.3.2.1p1 and 6.5.16p2. One const field prevents whole-object assignment.
struct Frozen { const int id; unsigned char data[]; };
int locked(struct Frozen *dst, struct Frozen *src)
{
    *dst = *src;
    return 0;
}
//! error@5:10
