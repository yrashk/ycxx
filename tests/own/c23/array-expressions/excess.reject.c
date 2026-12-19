// N3096 6.7.10. The positional value follows the designated final element.
void check(int n) {
    int row[2] = {[1] = n, n + 1}; //! error
}
