// N3096 6.7.2.3. The first declaration already introduced a union in this block.
int bad(void)
{
    union State volatile *p = 0;
    struct State *q = 0;
    return 0;
}
//! error[ycxx]@5:12
//! error[gcc]@5:12
//! error[clang]@5:5
