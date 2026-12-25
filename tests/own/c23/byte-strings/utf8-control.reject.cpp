// [dcl.init.string]. UTF-8 literals exclude signed char elements.
// FLAGS: -pedantic-errors
void check() {
    signed char row[] = u8"ab"; //! error
}
