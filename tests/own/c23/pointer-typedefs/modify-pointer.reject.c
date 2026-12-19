// N3096 6.5.16p2 and 6.7.8. Const on the alias qualifies the pointer.
void check(int *p, int *q) {
    typedef int *Cursor;
    const Cursor current = p;
    current = q; //! error
}
