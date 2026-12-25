// [conv.array]. Only the outer array undergoes conversion.
void consume(int *p);
void check() {
    int m[2][3] = {};
    consume(m); //! error
}
