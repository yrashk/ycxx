// N3096 6.7.2.3 and 6.7.8. The alias does not complete the structure.
int bad(void)
{
    struct T;
    typedef struct T T;
    T item;
    return 0;
}
//! error@6:7
