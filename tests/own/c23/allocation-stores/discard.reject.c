// N3096 6.5.16.1. The destination drops pointed-to const.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; };
struct Pair *slot;
void bad(const struct Pair *p)
{
    slot = p;
}
//! error[gcc]@7:10
//! error[clang]@7:10
//! error[ycxx]@7:12
