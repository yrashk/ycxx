// N3096 6.5.17. The right operand gives this comma expression void type.
// FLAGS: -pedantic-errors
int check(void) {
    return sizeof((void)0, (void)1); //! error
}
