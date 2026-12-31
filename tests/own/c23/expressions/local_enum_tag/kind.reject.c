// N3096 6.7.2.3p1. The visible tag denotes a structure.
struct Mode { int code; };
int bad(void) {
    enum Mode value;
    return 0;
}
//! error[ycxx]@4:10
//! error[gcc]@4:10
//! error[gcc]@4:15
//! error[clang]@4:5
