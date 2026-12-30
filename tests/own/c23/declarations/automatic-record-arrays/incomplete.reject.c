// N3096 6.7.6.2. The later definition cannot complete the element at this point.
struct Row;
int bad(void) {
    struct Row rows[3];
    return 0;
}
struct Row { int key; };
//! error[ycxx]@4:16
//! error[gcc]@4:16
//! error[clang]@4:20
