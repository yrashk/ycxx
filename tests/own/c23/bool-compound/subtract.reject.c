// N3096 6.5.16.2p1. Integer minus pointer is also invalid under 6.5.6.
bool subtract(bool b, int *p) {
    return b -= p; //! error
}
