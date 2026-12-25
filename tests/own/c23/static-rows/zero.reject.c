// N3096 6.7.6.2. Every constant dimension must be positive.
// FLAGS: -pedantic-errors
void check(void) {
    static int rows[3][0]; //! error
}
