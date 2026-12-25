// N3096 6.5.15 and 6.5.16. Both choices contribute qualifiers.
void check(int left) {
    const int a[2] = {};
    const int b[2] = {};
    (*(left ? &a : &b))[0] = 1; //! error
}
