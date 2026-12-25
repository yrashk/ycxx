// N3096 6.7.6.2. Every constant dimension must be positive.
void check(void) {
    int m[2][0]; //! error
}
