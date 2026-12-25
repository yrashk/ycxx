// N3096 6.7.3. An array and its elements share const qualification.
void check(void) {
    const int a[3] = {};
    void *p = &a; //! error
}
