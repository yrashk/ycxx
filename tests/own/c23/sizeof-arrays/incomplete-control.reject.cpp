// [expr.sizeof]. An array of unknown bound is incomplete.
int check() {
    return sizeof(int[]); //! error
}
