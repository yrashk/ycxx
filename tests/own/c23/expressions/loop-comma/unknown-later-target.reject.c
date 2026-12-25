// N3220 6.5.2p2.
int test(int i) {
    for (i = 0, absent = 1; i < 3; ++i) //! error
        ;
    return i;
}
