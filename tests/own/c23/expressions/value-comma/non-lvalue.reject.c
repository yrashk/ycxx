// N3220 6.5.18p2 and 6.5.4.2p1. The comma result cannot supply an object address in C.
int check(int value) {
    return *&(value, value); //! error
}
