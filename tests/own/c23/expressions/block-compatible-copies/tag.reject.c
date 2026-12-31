// N3096 6.2.7 and 6.5.16.1. Identical fields cannot reconcile different tags.
int tags(void)
{
    struct Pair { int x; int y; };
    struct Pair source = {3, 5};
    {
        struct Other { int x; int y; };
        struct Other local = {7, 11};
        local = source;
    }
    return 0;
}
//! error[ycxx]@9:17
//! error[gcc]@9:17
//! error[clang]@9:15
