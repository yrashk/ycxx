// N3096 6.7.10. A partially initialized braced row has no reusable slots.
// FLAGS: -pedantic-errors
void check(void) {
    int table[2][2] = {{1}, 2, 3, 4}; //! error
}
