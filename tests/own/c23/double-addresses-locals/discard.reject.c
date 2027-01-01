// N3096 6.5.16.1. Reassignment cannot discard the pointed-to qualification.
// FLAGS: -pedantic-errors
int bad(void)
{
    const double *view = nullptr;
    double *dp;
    dp = view;
    return 0;
}
//! error@7:8
