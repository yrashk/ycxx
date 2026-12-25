// N3096 6.5.3.2p3, 6.7.10p12 and 6.5.16.1p1.
int check(void) {
    const int value = 7;
    int *p = &value; //! error
    return *p;
}
