// N3096 6.6 and 6.7.10. The initializer must name a member and supply a constant.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; };
int bad(int n)
{
    struct Pair *p = &(static struct Pair){.z = 9};
    return p->x;
}
//! error[ycxx]@6:45
//! error[gcc]@6:45
//! error[clang]@6:24
