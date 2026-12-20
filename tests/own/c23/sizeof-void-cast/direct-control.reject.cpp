// [expr.sizeof]. A void expression cannot be measured.
// FLAGS: -pedantic-errors
int check() {
    return sizeof((void)0); //! error
}
