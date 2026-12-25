// N3096 6.7.6.2. The outer bound is a negative integer constant expression.
void check(void) {
    static int rows[1 - 2][3]; //! error
}
