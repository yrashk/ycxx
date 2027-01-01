// N3096 6.2.3. Objects and typedef names share the ordinary identifier namespace.
int bad(void)
{
    int Item = 0;
    typedef struct { int x; } Item;
    return 0;
}
//! error@5:31
