// N3220 6.3.2.1p1 and 6.5.17.1p2.
int invalid(const int value) {
    int copy = 0;
    return copy = value = 8; //! error
}
