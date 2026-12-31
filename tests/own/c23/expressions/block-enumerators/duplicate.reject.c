// N3096 6.2.3. A block variable and an enumerator occupy the ordinary name space.
int conflict(void) {
    int value = 1;
    enum { value = 5 };
    return value;
}
//! error@4:12
