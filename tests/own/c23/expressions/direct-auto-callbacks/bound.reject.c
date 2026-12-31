// N3096 6.7.6.2. Parameter adjustment cannot erase a constraint violation.
int inc(int *);
int call(void)
{
    int (*op)(int a[-1]) = inc;
    return 0;
}
//! error[ycxx]@5:21
//! error[gcc]@5:19
//! error[clang]@5:21
