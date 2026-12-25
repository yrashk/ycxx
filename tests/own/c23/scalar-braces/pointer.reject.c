// N3096 6.7.10. A nonzero integer cannot implicitly initialize a pointer.
void check(void) {
    int *p = {1}; //! error
}
