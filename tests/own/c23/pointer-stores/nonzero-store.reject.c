// N3096 6.3.2.3p3 and 6.5.16.1p1.
int check(void) {
    int *p = nullptr;
    p = 1; //! error
    return 0;
}
