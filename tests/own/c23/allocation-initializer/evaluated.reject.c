// N3096 6.5.2.2. A structure value cannot supply a byte count.
struct Pair { int x; int y; };
void *request(unsigned long);
int bad(void)
{
    struct Pair *p = request(*p);
    return 0;
}
//! error[gcc]@6:30
//! error[clang]@6:30
//! error[ycxx]@6:31
