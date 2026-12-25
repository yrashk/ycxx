// N3096 6.7.10p3. Exactly two elements fit the computed bound.
void check(void) {
    int values[5 - 3] = {1, 2, 3}; //! error:32
}
