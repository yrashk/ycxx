// N3220 6.8.1p3 and 6.5.2p2. The body ends before the controlling expression.
int test(void) {
    do {
        int again = 0;
    } while (again); //! error
    return 0;
}
