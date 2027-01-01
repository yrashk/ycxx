// N3096 6.7.2.3. The second declaration in the same block must keep the tag kind.
int conflict(void)
{
    struct Local;
    union Local;
    return 0;
}
//! error[ycxx]@5:11
//! error[gcc]@5:11
//! error[clang]@5:5
