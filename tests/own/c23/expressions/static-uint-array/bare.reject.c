// N3096 §§6.3.2.1, 6.7.10p12. Array decay cannot initialize an unsigned int.
unsigned int read_table(void) {
    static const unsigned int table[2] = {7, 9};
    unsigned int value = table;
    return value;
}
//! error[gcc]@4:26
//! error[clang]@4:18
//! error[ycxx]@4:26
