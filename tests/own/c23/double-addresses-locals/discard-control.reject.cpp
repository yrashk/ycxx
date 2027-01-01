// [conv.qual] and [expr.assign]. Reassignment cannot discard pointed-to const.
// FLAGS: -pedantic-errors
int bad(void)
{
    const double *view = nullptr;
    double *dp;
    dp = view; //! error
    return 0;
}
