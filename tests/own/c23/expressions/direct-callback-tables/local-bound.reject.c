// N3096 6.7.6.2. The extent applies to pointers, not the result type.
void bad(void) {
    int (*local[-2])(int) = {};
}
//! error[ycxx]@3:17
//! error[gcc]@3:11
//! error[clang]@3:17
