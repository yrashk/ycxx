// N3096 6.7.10. An initializer cannot discard the target's const qualification.
void check(const int *p) {
    int *slots[1] = {p}; //! error
}
