// N3220 6.5.17.1p2.
int test(int i) {
    while (i < 4)
        ++i, 1 += i; //! error
    return i;
}
