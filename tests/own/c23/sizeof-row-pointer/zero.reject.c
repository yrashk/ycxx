// N3096 6.7.6.2. A row bound must be positive even behind a pointer.
// FLAGS: -pedantic-errors
int width(void) {
    return sizeof(int (*)[0]); //! error
}
