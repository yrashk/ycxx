// N3096 6.5.2.2 and 6.7.10. The initializer omits the argument of the inner call.
enum Shift : short { Minimum = -32768 };
enum Shift echo(enum Shift);
int widen(enum Shift);
int test(void)
{
    int result = widen(echo());
    return result;
}
//! error[ycxx]@7:29
//! error[gcc]@7:24
//! error[clang]@7:29
