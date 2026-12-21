// N3096 6.7.10. Row conversion cannot erase the element qualifier.
void check(void) {
    const int m[2][3] = {{1}, {2}};
    int *p = m[1]; //! error
}
