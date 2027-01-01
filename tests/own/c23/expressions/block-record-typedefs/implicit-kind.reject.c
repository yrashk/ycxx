// N3096 6.7.2.3. The first declaration already introduced a union in this block.
int bad(void)
{
    typedef union State Choice;
    struct State { int code; };
    return 0;
}
//! error[ycxx]@5:12
//! error[gcc]@5:12
//! error[clang]@5:5
