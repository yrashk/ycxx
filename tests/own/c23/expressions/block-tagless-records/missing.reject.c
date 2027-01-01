// N3096 6.7. The declaration introduces no declarator, tag, or enumerator.
// FLAGS: -pedantic-errors
int bad(void)
{
    struct { int x; };
    return 0;
}
//! error[ycxx]@5:22
//! error[gcc]@5:12
//! error[clang]@5:5
