// [expr.assign]. Elements remain const after both subscripts.
void check() {
    static const int rows[2][3] = {{1}, {2}};
    rows[1][2] = 5; //! error
}
