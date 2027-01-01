// [dcl.pre]. A parameter is not a constant expression.
void check(int x)
{
    static_assert(x); //! error
}
