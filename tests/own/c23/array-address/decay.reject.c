// N3096 6.3.2.1. The array address does not have element pointer type.
void check(void) {
    int a[3];
    int *p = &a; //! error
}
