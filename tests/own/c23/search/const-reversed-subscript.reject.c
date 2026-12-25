// N3220 6.5.3.2p2, 6.3.2.1p1 and 6.5.17.1p2.
int write_at(const int *p, int i) {
    i[p] = 9; //! error
    return 0;
}
