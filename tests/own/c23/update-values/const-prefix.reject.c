// N3096 6.5.3.1p1. The pointer itself is const.
int check(int *const p) {
    return *--p; //! error
}
