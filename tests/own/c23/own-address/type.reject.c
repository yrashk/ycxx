// N3096 6.5.2.2. The object has a different type from the required target.
int present(int *p);
int check(void) {
    long x = present(&x); //! error
    return x;
}
