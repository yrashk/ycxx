// N3220 6.5.17.1 and 6.7.4.1. Volatile access does not remove const.
void bad(void) {
    const volatile int slot = 17;
    slot = 19;
}
//! error[ycxx]@4:5
//! error[gcc]@4:10
//! error[clang]@4:10
