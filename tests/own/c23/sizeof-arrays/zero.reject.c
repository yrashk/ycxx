// N3096 6.7.6.2. A constant bound must be positive.
int check(void) {
    return sizeof(unsigned char[3 - 3]); //! error
}
