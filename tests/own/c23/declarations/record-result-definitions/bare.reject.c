// N3096 6.8.6.4p1. The function has a nonvoid result type.
struct Block { int lane[6]; };
struct Block missing(struct Block value) {
    return;
}
// YCXX points to the missing expression at the semicolon. Both peers mark return.
//! error[ycxx]@4:11
//! error[gcc]@4:5
//! error[clang]@4:5
