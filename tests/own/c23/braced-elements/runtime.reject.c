// N3096 6.6. A local static still requires constant expressions inside braces.
void check(int n) {
    static int row[2] = {{3}, {n}}; //! error
}
