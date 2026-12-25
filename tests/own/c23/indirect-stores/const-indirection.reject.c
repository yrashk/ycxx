// N3096 6.3.2.1p1 and 6.5.16p2.
int replace(const int *p) {
    return (*p) = 5; //! error
}
