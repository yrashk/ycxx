// N3096 6.2.1 and 6.6. The hidden file array cannot supply the base address.
static int row[3];

void check(void) {
    int row[3];
    static int *saved = row + sizeof(char[1]); //! error
}
