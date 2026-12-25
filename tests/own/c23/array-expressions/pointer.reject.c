// N3096 6.5.16.1 and 6.7.10. An int element cannot take a pointer implicitly.
void check(int *p) {
    int row[2] = {1, p}; //! error
}
