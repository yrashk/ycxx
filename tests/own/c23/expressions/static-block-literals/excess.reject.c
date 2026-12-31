// N3096 6.7.10. Too many elements for a scalar.
// FLAGS: -pedantic-errors
int bad(void)
{
    int *p = &(static int){5, 7};
    return *p;
}
//! error[ycxx]@5:31
//! error[gcc]@5:31
//! error[clang]@5:16
