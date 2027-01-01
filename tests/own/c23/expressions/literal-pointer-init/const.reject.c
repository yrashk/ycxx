// N3096 6.5.16.1. Adding const to the destination referent forbids later stores.
int bad(void)
{
    const int *p = &(int){11};
    *p = 17;
    return 0;
}
//! error@5:8
