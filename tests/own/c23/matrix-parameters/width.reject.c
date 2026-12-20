// N3096 6.5.2.2. The argument converts to a pointer to a wider row.
void consume(int a[][2]);

void check(void) {
    int data[2][3] = {};
    consume(data); //! error
}
