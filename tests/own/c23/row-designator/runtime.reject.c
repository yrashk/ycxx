// N3096 6.6 and 6.7.10. Automatic storage still requires a constant index.
void check(int n) {
    int table[2][3] = {[n] = {4}}; //! error
}
