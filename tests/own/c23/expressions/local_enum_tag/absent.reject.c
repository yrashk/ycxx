// N3096 6.7.2.3p2. No completed enum tag is visible here.
// FLAGS: -pedantic-errors
int bad(void) {
    enum Missing local;
    return 0;
}
//! error[ycxx]@4:10
//! error[gcc]@4:10
//! error[gcc]@4:18
//! error[clang]@4:10
//! error[clang]@4:18
