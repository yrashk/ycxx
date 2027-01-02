// N3096 6.5.1.1. Spelling the result as signed int gives the same pointer type.
int apply(int f(int), int);
int bad(void)
{
    return _Generic(&apply, int (*)(int (*)(void), int): 1,
                    signed int (*)(int (*)(void), int): 2, default: 3);
}
//! error@6:21
