// N3220 6.5.3.2p2, 6.3.2.1p1 and 6.5.17.1p2.
void clear(const int *p) {
    p[0] = 0; //! error
}
