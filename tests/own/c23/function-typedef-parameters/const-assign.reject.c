// N3096 6.5.16. The pointer parameter is read-only inside the definition.
typedef int Fn(int);
int transform(Fn *const f, int x)
{
    f = 0;
    return f(x);
}
//! error[ycxx]@5:5
//! error[gcc]@5:7
//! error[clang]@5:7
