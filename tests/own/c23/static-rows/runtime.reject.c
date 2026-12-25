// N3096 6.6 and 6.7.10. An inner list still requires a static initializer.
void check(int value) {
    static int rows[2][2] = {{1}, {2, value}}; //! error
}
