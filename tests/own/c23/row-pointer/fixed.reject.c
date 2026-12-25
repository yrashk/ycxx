// N3096 6.5.16. The pointer itself is const.
void check(void) {
    int a[2], b[2];
    int (*const p)[2] = &a;
    p = &b; //! error
}
