// N3096 6.3.2.1p1, 6.5.2.1 and 6.5.16p2.
int replace(const int *p, int i) {
    return (p[i]) = 3; //! error
}
