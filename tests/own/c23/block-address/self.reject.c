// N3096 6.2.1 and 6.6. The declarator hides the file array before its initializer.
int values[2];
void check(void) {
    static int *values = values; //! error
}
