// N3096 6.5.3.2p1.
int check(int value) {
    int *p = &(value + 1); //! error
    return *p;
}
