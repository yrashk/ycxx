// N3096 6.5.3.4. The array's own bound cannot refer to its newly declared name.
void check(void) {
    static int row[sizeof row]; //! error
}
