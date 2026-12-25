// N3096 6.7.6.2. A fixed array bound must be positive.
void check(void) {
    typedef short Small[2], Bad[-1]; //! error
}
