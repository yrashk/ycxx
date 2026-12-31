// N3096 6.5.3. The operand must be a parenthesized type name.
// FLAGS: -pedantic-errors
unsigned long bad(int n) {
    return _Alignof(n);
}
//! error[ycxx]@4:21
//! error[gcc]@4:12
//! error[clang]@4:12
