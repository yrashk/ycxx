// N3096 6.7.2.3. The first pointer has already introduced a structure tag.
int bad(void)
{
    struct Link *p = 0;
    union Link *q = 0;
    return 0;
}
//! error[ycxx]@5:11
//! error[gcc]@5:11
//! error[clang]@5:5
