// N3096 6.7.6.2p1. An array size must have integer type.
void check(void) {
    int values[nullptr]; //! error
}
