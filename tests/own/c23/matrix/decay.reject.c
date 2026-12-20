// N3096 6.3.2.1. The matrix converts to a pointer to a row.
void consume(int *p);
void check(void) {
    int m[2][3] = {};
    consume(m); //! error
}
