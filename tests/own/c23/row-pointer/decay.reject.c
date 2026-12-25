// N3096 6.3.2.1. Decay produces an element pointer, not a row pointer.
void check(void) {
    int a[2];
    int (*p)[2] = a; //! error
}
