// [dcl.init.string]. The final null character requires another element.
// FLAGS: -pedantic-errors
void check() {
    unsigned char tag[2] = "xy"; //! error
}
