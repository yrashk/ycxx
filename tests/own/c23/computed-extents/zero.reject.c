// N3096 6.7.6.2p1. Unsigned arithmetic produces a constant zero.
void check(void) {
    int values[3U - 3U]; //! error
}
