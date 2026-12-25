// N3096 6.5.16. Each pointer object is const.
void check(int *p) {
    int *const slots[1] = {p};
    slots[0] = nullptr; //! error
}
