// N3096 6.7p3. The second declarator changes a pointer into a scalar.
void check(void) {
    typedef int *Entry, Entry; //! error:25
}
