// FLAGS: -pedantic-errors
// N3096 6.7.6.2. A constant bound must be positive.
void declare(void) {
    typedef int *Empty[2 - 2]; //! error
}
