// N3096 6.8.6.4. An explicit return still needs a value.
// FLAGS: -pedantic-errors
int *select_cell(int *p, int flag) {
    if (flag) return p;
    return; //! error
}
