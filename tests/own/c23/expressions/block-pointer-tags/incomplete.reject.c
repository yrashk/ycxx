// N3096 6.7.2.3 and 6.7.6.1. Only the pointer has a complete type.
int bad(void)
{
    union State *p = 0;
    union State item;
    return 0;
}
//! error@5:17
