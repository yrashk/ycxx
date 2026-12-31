// N3096 6.6 and 6.7.10. An argument cannot initialize static storage.
// FLAGS: -pedantic-errors
int bad(int n)
{
    int *p = &(static int){n};
    return *p;
}
//! error[ycxx]@5:28
//! error[gcc]@5:28
//! error[clang]@5:16
