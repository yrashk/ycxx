// N3096 6.7.10. A third designator cannot subscript an integer.
void check(void) {
    int grid[2][3] = {[1][2][0] = 7}; //! error
}
