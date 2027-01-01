// N3096 6.7.6.2. Parameter adjustment cannot erase a constraint violation.
// A null initializer remains valid even if the compiler recovers a different prototype.
int call(void)
{
    int (*op)(int a[-1]) = 0;
    return 0;
}
//! error[ycxx]@5:21
//! error[gcc]@5:19
//! error[clang]@5:21
