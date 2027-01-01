// [expr.call]. The returned function requires one argument.
int (*pick(void))(int);
int bad()
{
    return pick()(); //! error
}
