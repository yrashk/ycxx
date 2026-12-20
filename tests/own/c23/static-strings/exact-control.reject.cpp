// [dcl.init.string]. C++ requires a slot for the terminating null.
// FLAGS: -pedantic-errors
void check() {
    static signed char exact[3] = "x\0y"; //! error
}
