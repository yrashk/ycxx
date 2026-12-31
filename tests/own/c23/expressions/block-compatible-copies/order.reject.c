// N3096 6.2.7 and 6.5.16.1. Equal size cannot substitute for matching member order.
int order(void)
{
    struct Pair { int x; int y; };
    struct Pair source = {3, 5};
    {
        struct Pair { int y; int x; };
        struct Pair local = {7, 11};
        source = local;
    }
    return 0;
}
//! error[ycxx]@9:18
//! error[gcc]@9:18
//! error[clang]@9:16
