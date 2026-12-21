// N3096 6.7.10. The outer designator is bounded by the number of rows.
void check(void) {
    int table[2][4] = {[2] = {4}}; //! error:25
}
