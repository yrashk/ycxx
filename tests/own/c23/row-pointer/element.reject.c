// N3096 6.5.16. The pointed-to row has const elements.
void check(void) {
    const int a[2] = {3, 5};
    const int (*p)[2] = &a;
    (*p)[1] = 7; //! error
}
