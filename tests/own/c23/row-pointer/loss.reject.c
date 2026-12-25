// N3096 6.7.3. A pointer to a const row cannot initialize a writable view.
void check(void) {
    const int a[2] = {3, 5};
    int (*p)[2] = &a; //! error
}
