// N3096 6.5.16. The pointed-to integer is const through this expression.
void check(const int *p) {
    const int *slots[1] = {p};
    *slots[0] = 7; //! error
}
