// N3096 §6.5.16p2. A const element is not a modifiable lvalue.
void invalid(void) {
    static const unsigned int table[2] = {7, 9};
    table[1] = 11;
}
//! error[ycxx]@4:10
//! error[gcc]@4:14
//! error[clang]@4:14
