// N3096 6.7.10. Static initialization still requires constant values.
void check(int n) {
    static int row[2] = {[1] = n + 1}; //! error
}
