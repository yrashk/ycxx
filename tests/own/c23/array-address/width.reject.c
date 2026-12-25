// N3096 6.5.6. Subtraction requires compatible pointed-to types.
int check(void) {
    int a[2];
    int b[3];
    return &a - &b;
}
//! error[gcc]@5:15
//! error[clang]@5:15
//! error[ycxx]@5:17
