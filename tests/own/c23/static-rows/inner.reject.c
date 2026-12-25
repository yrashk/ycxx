// N3096 6.7.10. A third initializer cannot spill into the next row.
void check(void) {
    static int rows[2][2] = {{1, 2, 3}, {4}}; //! error:37
}
