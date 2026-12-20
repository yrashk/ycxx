// N3096 6.7.10. A third row exceeds the outer bound.
void check(void) {
    static int rows[2][3] = {{1}, {2}, {3}}; //! error:40
}
