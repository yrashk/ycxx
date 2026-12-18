// N3220 6.5.3.2p2, 6.3.2.1p1 and 6.5.3.5p1.
void advance(const unsigned *p) {
    p[0]++; //! error
}
