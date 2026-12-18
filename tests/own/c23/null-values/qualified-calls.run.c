// N3220 6.3.2.3p3, 6.4.4.6 and 6.5.3.3p2.
// PEER: observer.cpp
int observe(int, const void *, volatile short *, const char *, int);

int pass_nulls(void) {
    return observe(13, nullptr, 0x0UL, 0, 37);
}

int pass_radices(void) {
    return observe(23, 00U, 0b0LL, nullptr, 41);
}
