// [dcl.init.string]. C++ requires room for the final null.
// FLAGS: -pedantic-errors
typedef char Tag[3];
void check() {
    static Tag text = "x\0y"; //! error
}
