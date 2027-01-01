// N3096 6.2.7 and 6.7.10. Corresponding fields need compatible types.
int fields(void)
{
    struct Pair { int x; int y; };
    struct Pair source = {3, 5};
    {
        struct Pair { int x; unsigned int y; };
        struct Pair local = source;
    }
    return 0;
}
//! error[ycxx]@8:29
//! error[gcc]@8:29
//! error[clang]@8:21
