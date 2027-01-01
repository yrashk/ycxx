// N3096 6.5.16.1 and 6.7.10. The inner pointer must have a compatible target type.
// FLAGS: -pedantic-errors
int bad(int n)
{
    {
        long *p = &(int){n};
    }
    return n;
}
//! error[ycxx]@6:19
//! error[gcc]@6:19
//! error[clang]@6:15
