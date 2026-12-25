// N3220 6.5.18p1.
int test(int i) {
    for (i = 0; i < 3; ++i, ) //! error
        ;
    return i;
}
