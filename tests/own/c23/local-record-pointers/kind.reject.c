// N3096 6.7.2.3. The visible tag already denotes a union.
union Entry { int value; };
int measure(void) {
    struct Entry *cursor;
    return 0;
}
//! error[ycxx]@4:12
//! error[gcc]@4:12
//! error[clang]@4:5
