// N3096 6.5.16.2p1. A pointer is permitted on the left of += only.
// XFAIL: gcc,clang Both peers accept bool += pointer as an extension (#4176).
bool add(bool b, int *p) {
    return b += p; //! error:14
}
