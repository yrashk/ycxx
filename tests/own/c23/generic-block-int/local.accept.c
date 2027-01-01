// N3096 6.5.1.1p2-4 and 6.7.11. An uninitialized controller is not read.
void check(void)
{
    int x;
    static_assert(_Generic(x, int: 1, default: 0));
}
