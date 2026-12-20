// N3096 6.7.10. The positional successor would lie outside the array.
void check(void) {
    static short row[2] = {[1] = 7, 11}; //! error
}
