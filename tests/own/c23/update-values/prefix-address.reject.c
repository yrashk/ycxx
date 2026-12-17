// N3096 6.5.3.1p2, 6.5.16p3 and 6.5.3.2p1. The prefix result is not an lvalue in C.
int check(int n) {
    int *p = &(++n); //! error
    return *p;
}
