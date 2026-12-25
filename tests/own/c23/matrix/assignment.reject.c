// N3096 6.5.16. A row is an array and cannot be assigned.
void check(void) {
    int m[2][3] = {};
    m[1] = m[0]; //! error
}
