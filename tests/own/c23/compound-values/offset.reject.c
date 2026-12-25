// N3096 §6.5.16.2p1. A pointer offset must have integer type.
void advance(int *p, int *q) {
    p += q; //! error@3:7
}
