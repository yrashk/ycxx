// [expr.ass]. The function type drops const but the parameter object retains it.
typedef int Fn(int);
int transform(Fn *const f, int x)
{
    f = nullptr;
    return f(x);
}
//! error@5:7
