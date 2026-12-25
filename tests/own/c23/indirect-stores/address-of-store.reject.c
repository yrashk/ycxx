// N3096 6.5.16p3 and 6.5.3.2p1. A C assignment does not yield an lvalue.
int check(int *p) {
    int *q = &(*p = 7); //! error
    return *q;
}
