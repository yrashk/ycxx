// N3096 6.3.2.3p3 and 6.5.9p2. A nonzero constant cannot compare equal to a pointer.
int check(int *p) {
    return p == 2 * 3 - 5; //! error:14
}
