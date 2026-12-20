// N3096 6.7.10. No slot follows the last designated element.
void check(int *p) {
    int *slots[2] = {[1] = p, p}; //! error
}
