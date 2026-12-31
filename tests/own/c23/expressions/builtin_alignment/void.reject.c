// N3096 6.5.3.4. Qualifying void cannot make it complete.
// FLAGS: -pedantic-errors
unsigned long bad(void) {
    return alignof(const void);
}
//! error[ycxx]@4:20
//! error[gcc]@4:20
//! error[clang]@4:12
