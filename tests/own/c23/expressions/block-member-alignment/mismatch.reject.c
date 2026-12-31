// N3096 6.2.7 and 6.7.5. Corresponding members have different alignment requirements.
// FLAGS: -pedantic-errors
// XFAIL: clang #4900 Clang accepts this copy despite the differing alignment.
int mismatch(void)
{
    struct Pair { int x; int y; };
    struct Pair source = {3, 5};
    {
        struct Pair { alignas(8) int x; int y; };
        struct Pair local = source;
        return local.x;
    }
}
//! error@10:29
