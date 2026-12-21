// N3096 6.5.3.4. A direct cast to void has incomplete type.
// FLAGS: -pedantic-errors
int check(void) {
    return sizeof((void)0); //! error
}
