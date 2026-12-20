// N3096 6.7.10. The outer array has room for only one row.
void check(void) {
    int m[1][2] = {{1}, {2}}; //! error
}
