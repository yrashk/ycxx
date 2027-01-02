// N3096 6.7.6.3. A nested prototype cannot end in a comma.
int apply(int f(int), int);
int bad(void)
{
    return _Generic(&apply, int (*)(int (*)(int,), int): 1);
}
//! error[ycxx]@5:49
//! error[gcc]@5:49
//! error[gcc]@5:52
//! error[clang]@5:49
