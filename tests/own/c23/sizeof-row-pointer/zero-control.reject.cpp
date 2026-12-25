// [dcl.array]. Grouping does not permit a zero bound.
// FLAGS: -pedantic-errors
int width() {
    return sizeof(int (*)[0]); //! error
}
