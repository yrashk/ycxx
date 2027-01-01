// N3220 6.7.7.3p1. A pointer declarator does not exempt a zero bound.
// FLAGS: -pedantic-errors
struct Grid {
    int (*row)[0];
};
//! error[gcc]@4:11
//! error[clang]@4:16
//! error[ycxx]@4:16
