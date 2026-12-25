// N3096 6.7.6.2p1. The signed result is negative even though its low word is 1.
void check(void) {
    int values[1LL - 4294967296LL]; //! error
}
