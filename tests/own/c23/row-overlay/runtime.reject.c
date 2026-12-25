// N3096 6.6 and 6.7.10. Each designator needs a constant index.
void check(int n) {
    int table[2][3] = {[1][n] = 5}; //! error
}
