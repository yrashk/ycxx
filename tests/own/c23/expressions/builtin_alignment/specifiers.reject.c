// N3096 6.7.2. An unsigned floating type is not a permitted combination.
unsigned long bad(void) {
    return alignof(unsigned double);
}
//! error[ycxx]@3:29
//! error[gcc]@3:29
//! error[clang]@3:20
