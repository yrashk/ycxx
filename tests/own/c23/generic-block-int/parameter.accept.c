// N3096 6.5.1.1p2-4, 6.6p8 and 6.7.11. Only 1 is selected.
void check(int x)
{
    static_assert(_Generic(x, int: 1));
}
