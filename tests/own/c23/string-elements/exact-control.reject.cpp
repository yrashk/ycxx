// [dcl.init.string]. C++ requires room for the terminator.
void check() {
    char row[2] = {"a" "b",}; //! error
}
