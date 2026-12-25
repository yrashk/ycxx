// N3096 6.7.10. The inner bound still limits each braced row.
// FLAGS: -pedantic-errors
void check(void) {
    int data[][2] = {{1, 2, 3}, {4}}; //! error
}
