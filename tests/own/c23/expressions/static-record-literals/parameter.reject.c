// N3096 6.6 and 6.7.10. The initializer must name a member and supply a constant.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; };
int bad(int n)
{
    struct Pair *p = &(static struct Pair){.x = n};
    return p->x;
}
//! error[ycxx]@6:49
//! error[gcc]@6:49
//! error[clang]@6:24
