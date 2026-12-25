// N3096 6.7.6.1. The qualifier belongs to the pointer.
void check(int *input) {
    int (*const p) = input;
    p = nullptr; //! error
}
