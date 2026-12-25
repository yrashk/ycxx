// N3096 6.5.16.1. Address formation preserves the element qualifier.
void check(void) {
    static const int row[2] = {3, 5};
    static int *p = &row[1]; //! error
}
