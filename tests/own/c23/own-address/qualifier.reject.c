// N3096 6.5.2.2. The argument would discard const.
int present(int *p);
int check(void) {
    const int x = present(&x); //! error
    return x;
}
