// N3096 6.6 and 6.7.10. An automatic object cannot supply a static address.
void check(void) {
    int local = 3;
    static int *slots[1] = {&local}; //! error
}
