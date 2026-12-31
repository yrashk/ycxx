// N3096 6.5.2.3p2. The address points to an integer.
void bad(void) {
    int badge;
    (&badge)->serial = 7;
}
//! error[ycxx]@4:15
//! error[gcc]@4:13
//! error[clang]@4:13
