// N3096 6.5.16.1 and 6.7.10. A pointer cannot initialize the integer clause.
// FLAGS: -pedantic-errors
int bad(int *p)
{
    int value = (int){p};
    return value;
}
//! error@5:23
