// N3096 6.6 and 6.7.10. The second occurrence requires the stored value.
void check(int n) {
    static int values[2] = {sizeof n, n}; //! error
}
