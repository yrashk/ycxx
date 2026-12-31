// N3096 6.5.3.2p4 and 6.5.2.2p1. Indirection yields an int object.
int bad(int *cb, int n) {
    return (*cb)(n);
}
//! error[ycxx]@3:14
//! error[gcc]@3:13
//! error[clang]@3:17
