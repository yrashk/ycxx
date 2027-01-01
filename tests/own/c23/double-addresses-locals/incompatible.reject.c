// N3096 6.7.10 and 6.5.16.1. The pointed-to arithmetic types differ.
// FLAGS: -pedantic-errors
int bad(int *source)
{
    double *dp = source;
    return 0;
}
//! error[gcc]@5:18
//! error[clang]@5:13
//! error[ycxx]@5:18
