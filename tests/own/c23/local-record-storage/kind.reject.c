// N3096 6.7.2.3. The visible tag names a union.
union Entry { int value; };
int reserve(void) {
    struct Entry slot;
    return 0;
}
//! error[ycxx]@4:12
//! error[gcc]@4:12
//! error[gcc]@4:18
//! error[clang]@4:5
