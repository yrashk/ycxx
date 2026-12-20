// N3096 6.7.10. An initializer comma separates two values.
void check(int input) {
    int value = {input, 2}; //! error
}
