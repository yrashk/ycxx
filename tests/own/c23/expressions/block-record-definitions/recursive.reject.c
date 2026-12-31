// N3096 6.7.2.1. A recursive member needs a complete object type.
int bad(void)
{
    struct Node { int key; struct Node child; };
    return 0;
}
//! error[ycxx]@4:28
//! error[gcc]@4:40
//! error[clang]@4:40
