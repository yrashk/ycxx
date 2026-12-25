// [expr.assign]. Spell the adjusted const pointer directly in C++.
void advance(int *const a) {
    a = a + 1; //! error
}
