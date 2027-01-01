// N3096 6.6p8 and 6.7.11p3. A selected parameter expression is nonconstant.
void check(int x)
{
    static_assert(_Generic(x, int: x));
}
//! error[ycxx]@4:36
//! error[gcc]@4:19
//! error[clang]@4:19
