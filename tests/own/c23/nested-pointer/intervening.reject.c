// N3096 6.5.16.1. C still requires compatible pointed-to pointer types.
void check(int **p) {
    const int *const *q = p; //! error
}
