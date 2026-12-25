// N3096 6.6 and 6.7.10. Reading an automatic object is not a constant offset.
static int values[4];

void check(int index) {
    static int *saved = values + index; //! error
}
