// N3096 6.7.6.2. A constant bound must be positive even behind a pointer.
// FLAGS: -pedantic-errors
void check(void) {
    int (*p)[2 - 2]; //! error
}
