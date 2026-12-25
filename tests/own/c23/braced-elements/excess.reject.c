// N3096 6.7.10. The second value cannot spill into the next array element.
// FLAGS: -pedantic-errors
void check(void) {
    int row[2] = {{3, 5}}; //! error:23
}
