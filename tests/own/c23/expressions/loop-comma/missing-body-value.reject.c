// N3220 6.5.17.1p1.
int test(int i) {
    while (i < 4)
        ++i, i += ; //! error
    return i;
}
