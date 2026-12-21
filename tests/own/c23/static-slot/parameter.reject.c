// N3096 6.2.1 and 6.6. The parameter hides the file object.
static int cell;

void check(int cell) {
    static int *saved = &cell; //! error
}
