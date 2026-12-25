// N3096 6.7.6.1 and 6.7.8. Const before the base type qualifies both pointees.
int main(void) {
    typedef const int *View, *const Fixed;
    const int a = 13;
    const int b = 29;
    Fixed first = &a;
    View next = first;
    next = &b;
    return *first + *next != 42;
}
