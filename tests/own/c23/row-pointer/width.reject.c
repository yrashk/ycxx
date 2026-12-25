// N3096 6.7.10. The pointed-to arrays have different bounds.
void check(void) {
    int a[2];
    int (*p)[3] = &a; //! error
}
