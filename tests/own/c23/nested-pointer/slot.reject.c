// N3096 6.5.16. The pointer in the slot is const.
void check(int *const *q) {
    *q = nullptr; //! error
}
