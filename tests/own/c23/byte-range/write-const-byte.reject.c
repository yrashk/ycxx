// N3220 6.3.2.1p1, 6.5.3.2 and 6.5.17.1p2.
int replace(const unsigned char *p, int i) {
    p[i] = 7; //! error
    return 0;
}
