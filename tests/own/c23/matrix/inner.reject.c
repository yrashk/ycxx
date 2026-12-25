// N3096 6.7.10. The third element cannot spill into the next row.
void check(void) {
    int m[2][2] = {{1, 2, 3}, {4}}; //! error:27
}
