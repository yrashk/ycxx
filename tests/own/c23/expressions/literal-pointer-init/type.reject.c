// N3096 6.5.16.1 and 6.7.10. The pointed-to integer types differ.
// FLAGS: -pedantic-errors
int bad(void)
{
    long *p = &(int){7};
    return 0;
}
//! error[ycxx]@5:15
//! error[gcc]@5:15
//! error[clang]@5:11
