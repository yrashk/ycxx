// N3096 6.7.6.2. Inner constant bounds must also be positive.
int check(void) {
    return sizeof(int[2][-1]); //! error
}
