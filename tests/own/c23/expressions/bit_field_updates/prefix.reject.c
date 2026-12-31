// N3096 6.5.3.1p1. A const field cannot be incremented.
struct Dial { const signed int bias : 9; };
int bad(struct Dial *p) {
    return ++p->bias;
}
// XFAIL: gcc #4818 GCC 16.2 accepts increment of a const-qualified bit-field.
//! error[ycxx]@4:17
//! error[clang]@4:12
//! error[gcc]@4:12
