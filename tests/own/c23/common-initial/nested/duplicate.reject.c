// N3096 6.7.2.1. Both declarations belong to the same inner member namespace.
void bad(void)
{
    union {
        struct { int key; int key; } row;
    } value;
}
//! error@5:31
