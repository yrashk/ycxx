// N3096 6.7.10. An overriding designator must still name an existing row.
struct Pair { int x; int y; };
struct Frame { struct Pair rows[2]; int tail; };

int bad(void)
{
    struct Frame frame = {11, 13, 17, 19, 23, .rows[2] = {.y = 29}};
    return frame.tail;
}
//! error@7:53
