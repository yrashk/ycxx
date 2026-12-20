// N3096 6.6 and 6.7.10. A parameter cannot supply the constant index.
void check(int i) {
    static int row[4] = {[i] = 5}; //! error
}
